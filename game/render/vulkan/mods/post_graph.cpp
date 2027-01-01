#include "post_graph.h"
#include <shaderc/shaderc.hpp>
#include <spirv-tools/libspirv.h>
#include <spirv/unified1/spirv.hpp>
#include <algorithm>
#include <cmath>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace pal4::vkmods {
namespace {
using Names=std::vector<std::string>;
struct Source {
    std::string id,origin,body,write,format{"rgba8"};
    Names reads,after,before;
    std::array<float,4> parameters{};
};
[[noreturn]] void reject(const std::string& why){throw std::invalid_argument("render.post."+why);}
void name(const std::string& s){
    if(s.empty() || s.size()>96 || s.find("..")!=s.npos ||
       s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")!=s.npos)reject("name: "+s);
}
Names split(std::string s){
    Names out;
    for(std::size_t pos=0;;){
        const auto comma=s.find(',',pos);
        auto token=s.substr(pos,comma-pos);
        if(token.empty() || out.size()>=16)reject("list");
        out.push_back(token);
        if(comma==s.npos)return out;
        pos=comma+1;
    }
}
// Authors supply one function, not a descriptor layout, entry point or a
// raw SPIR-V file. Keep loops, arrays, global definitions and preprocessing
// outside this bounded full-screen ABI.
void body(const Source& src){
    const auto& text=src.body;
    if(text.find_first_of("#[]\\\0",0,5)!=text.npos || text.find("/*")!=text.npos)
        reject("source: "+src.id);
    static const std::set<std::string> forbidden{"for","do","while","discard","layout","uniform","buffer",
        "in","out","inout","struct","shared","atomic_uint","subpassInput","main","double","void",
        "texelFetch","texelFetchOffset"};
    int depth=0,functions=0;
    for(std::size_t i=0;i<text.size();){
        auto c=text[i];
        if(c=='/' && i+1<text.size() && text[i+1]=='/'){
            i=text.find_first_of("\r\n",i);if(i==text.npos)break;continue;
        }
        if(c=='{'){if(!depth++)++functions;}
        if(c=='}' && --depth<0)reject("scope: "+src.id);
        if(c==';' && !depth)reject("global: "+src.id);
        constexpr std::string_view word="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
        if(word.find(c)==word.npos){++i;continue;}
        const auto end=text.find_first_not_of(word,i);
        const auto part=text.substr(i,end-i);
        if(forbidden.contains(part)||part.starts_with("gl_")||part.starts_with("image")||part.starts_with("atomic"))
            reject("forbidden: "+part);
        i=end;
    }
    if(depth || functions!=1)reject("function: "+src.id);
}
Source parse(PostSource file){
    constexpr std::string_view prefix="render/pass/";
    if(!file.key.starts_with(prefix) || file.glsl.size()>16384)reject("file: "+file.key);
    Source src;
    src.id=file.key.substr(prefix.size());
    name(src.id);name(file.owner);
    src.origin=file.owner+"/"+file.key;
    const auto newline=file.glsl.find('\n');
    if(newline==file.glsl.npos)reject("header: "+src.id);
    std::istringstream fields(file.glsl.substr(0,newline));
    std::string tag,token;
    if(!(fields>>tag>>token) || tag!="//" || token!="@pass")reject("header: "+src.id);
    std::set<std::string> seen;
    while(fields>>token){
        const auto pos=token.find('=');
        const auto key=token.substr(0,pos);
        if(pos==token.npos || !seen.insert(key).second)reject("declaration: "+token);
        const auto value=token.substr(pos+1);
        if(key=="reads")src.reads=split(value);
        else if(key=="writes")src.write=value;
        else if(key=="format")src.format=value;
        else if(key=="after")src.after=split(value);
        else if(key=="before")src.before=split(value);
        else if(key=="params"){
            auto args=split(value);
            if(args.size()!=4)reject("params: "+src.id);
            for(std::size_t i=0;i<args.size();++i){
                const auto& a=args[i];auto& f=src.parameters[i];
                std::istringstream stream(a);stream.imbue(std::locale::classic());
                if(!(stream>>f) || !stream.eof() || !std::isfinite(f) || std::abs(f)>65504.f)
                    reject("params: "+src.id);
            }
        }else reject("field: "+key);
    }
    if(src.reads.empty() || src.reads.size()>4 || src.write=="scene")reject("bindings: "+src.id);
    name(src.write);
    for(const auto& input:src.reads){name(input);if(input=="display")reject("read-display");}
    if((src.format!="rgba8" && src.format!="rgba16f") || (src.write=="display" && src.format!="rgba8"))
        reject("format: "+src.id);
    src.body=file.glsl.substr(newline+1);
    body(src);
    return src;
}

std::vector<std::uint32_t> compile(shaderc::Compiler& compiler,const std::string& text,
                                    shaderc_shader_kind kind,const std::string& origin){
    shaderc::CompileOptions settings;
    settings.SetTargetEnvironment(shaderc_target_env_vulkan,shaderc_env_version_vulkan_1_0);
    auto result=compiler.CompileGlslToSpv(text,kind,origin.c_str(),settings);
    if(result.GetCompilationStatus()!=shaderc_compilation_status_success)reject("compile: "+origin+" "+result.GetErrorMessage());
    std::vector<std::uint32_t> words(result.cbegin(),result.cend());
    if(words.size()<5 || words.size()>16384)reject("size: "+origin);
    auto context=spvContextCreate(SPV_ENV_VULKAN_1_0);
    if(!context)reject("validator");
    spv_diagnostic diagnostic=nullptr;
    const auto valid=spvValidateBinary(context,words.data(),words.size(),&diagnostic);
    spvDiagnosticDestroy(diagnostic);
    spvContextDestroy(context);
    if(valid!=SPV_SUCCESS)reject("spirv: "+origin);
    unsigned samples=0;
    for(std::size_t i=5;i<words.size();i+=words[i]>>16){
        const auto op=words[i]&65535u;
        if(op==spv::OpLoopMerge || op==spv::OpKill || op==spv::OpImageFetch ||
           op==spv::OpImageRead || op==spv::OpImageWrite || op==spv::OpImageTexelPointer ||
           (op==spv::OpCapability && words[i+1]!=spv::CapabilityShader && words[i+1]!=spv::CapabilityImageQuery))
            reject("capability: "+origin);
        if(op>=spv::OpImageSampleImplicitLod && op<=spv::OpImageDrefGather && ++samples>32)
            reject("sampling-budget: "+origin);
    }
    return words;
}
}

std::shared_ptr<const PostGraph> CompilePostGraph(std::vector<PostSource> sources){
    if(sources.empty())return {};
    if(sources.size()>16)reject("pass-count");
    std::map<std::string,Source> files;
    std::map<std::string,std::string> formats{{"scene","rgba8"}};
    for(auto& file:sources){
        auto s=parse(std::move(file));
        if(!formats.emplace(s.write,s.format).second)reject("multiple-writers: "+s.write);
        if(!files.emplace(s.id,std::move(s)).second)reject("duplicate-pass");
    }
    for(const auto& [id,s]:files)for(const auto& later:s.before){
        if(!files.contains(later))reject("missing-pass: "+later);
        files.at(later).after.push_back(id);
    }
    Graph graph{{{"scene","rgba8"}},{},{"display"}};
    for(const auto& [id,s]:files){
        Pass pass{id,{},{{s.write,s.format,1,s.write=="display"}},s.after};
        for(const auto& read:s.reads){
            if(!formats.contains(read))reject("missing-input: "+read);
            pass.reads.push_back({read,formats.at(read)});
        }
        graph.passes.push_back(std::move(pass));
    }
    auto out=std::make_shared<PostGraph>();
    out->plan=Schedule(graph);
    if(out->plan.order.empty() || files.at(out->plan.order.back()).write!="display")
        reject("display-not-last");
    if(out->plan.slots>8)reject("slot-budget");
    std::map<std::string,std::size_t> slots{{"scene",0}};
    out->formats.resize(out->plan.slots+1,"rgba8");
    for(const auto& life:out->plan.temporaries){
        slots.emplace(life.resource.name,life.slot+1);
        out->formats[life.slot+1]=life.resource.format;
    }
    shaderc::Compiler compiler;
    if(!compiler.IsValid())reject("shaderc");
    out->vertex=compile(compiler,R"(#version 450
layout(location=0) out vec2 texCoord;
void main(){
    texCoord=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
    gl_Position=vec4(texCoord*2.0-1.0,0.0,1.0);
})",shaderc_vertex_shader,"post.vert");
    for(const auto& id:out->plan.order){
        const auto& s=files.at(id);
        PostPass p;p.id=id;p.origin=s.origin;p.parameters=s.parameters;
        if(s.write!="display")p.output=slots.at(s.write);
        std::string glsl=R"(#version 450
layout(location=0) in vec2 texCoord;
layout(location=0) out vec4 outputColor;
layout(push_constant) uniform PostParams {vec2 texel; vec2 extent; vec4 params;};
)";
        for(const auto& input:s.reads){
            const auto n=std::to_string(p.inputs.size());
            glsl+="layout(set=0,binding="+n+") uniform sampler2D source"+n+";\n";
            p.inputs.push_back(slots.at(input));
        }
        glsl+="#line 2\n"+s.body+"\nvoid main(){outputColor=effect(texCoord);}\n";
        p.fragment=compile(compiler,glsl,shaderc_fragment_shader,s.origin);
        out->passes.push_back(std::move(p));
    }
    return out;
}
detail::PostRequest& detail::CurrentPostRequest() noexcept{
    static thread_local PostRequest request;
    return request;
}
detail::PostRequest detail::PreparePostRequest(std::shared_ptr<const PostGraph> graph){
    auto& r=detail::CurrentPostRequest();
    PostStatus status;
    status.revision=r.status.revision+1;
    if(graph)for(const auto& p:graph->passes)status.origins.push_back(p.origin);
    return {std::move(graph),std::move(status)};
}
void PublishPostGraph(std::shared_ptr<const PostGraph> graph){
    detail::CurrentPostRequest()=detail::PreparePostRequest(std::move(graph));
}
const PostStatus& PostGraphStatus()noexcept{return detail::CurrentPostRequest().status;}
}
