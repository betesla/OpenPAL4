#include "compiler.h"
#include "forward.h"
#include "vk_mod_fragment.h"
#include <shaderc/shaderc.hpp>
#include <spirv-tools/libspirv.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace pal4::vkmods {
namespace {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
using Names=std::vector<std::string>;
[[noreturn]] void Error(std::string reason){throw std::runtime_error("render."+reason);}
void CheckName(std::string_view name){
    if(name.empty() || name.size()>128 || name.front()=='/' || name.back()=='/' ||
       name.find("..")!=name.npos || name.find("//")!=name.npos ||
       name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./")!=name.npos)
        Error("module.name: "+std::string(name));
}
Names List(std::string_view value){
    Names result;
    std::set<std::string> seen;
    for(;;){
        const auto comma=value.find(',');
        const auto name=value.substr(0,comma);
        CheckName(name);
        if(!seen.emplace(name).second)Error("module.duplicate-name: "+std::string(name));
        result.emplace_back(name);
        if(comma==value.npos)return result;
        value.remove_prefix(comma+1);
    }
}

// A module can ship a second implementation of the same contract. Compile
// only the selected body; missing high-end inputs never reach the driver.
struct Bodies {
    std::size_t separator=std::string::npos,start{};
    std::string capabilities;
};
Bodies Split(const Module& m){
    const auto& source=m.source;
    constexpr std::string_view tag="\n// @fallback";
    const auto split=source.find(tag);
    if(split==source.npos)return {};
    const auto offset=split+tag.size();
    const auto newline=source.find('\n',offset);
    if(m.required || newline==source.npos || newline+1==source.size() ||
       source.find(tag,offset)!=source.npos)Error("module.fallback: "+m.key);
    auto declaration=source.substr(offset,newline-offset);
    if(declaration.ends_with('\r'))declaration.pop_back();
    constexpr std::string_view prefix=" capability=";
    if(!declaration.starts_with(prefix))Error("module.fallback: "+m.key);
    auto capabilities=declaration.substr(prefix.size());
    List(capabilities);
    return {split+1,newline+1,std::move(capabilities)};
}
Names PrivateNames(const Module& m){
    const auto header=m.source.substr(0,m.source.find('\n'));
    std::istringstream fields(header);
    std::string token;
    while(fields>>token)if(token.starts_with("private=")){
        auto names=List(token.substr(8));
        for(const auto& name:names){
            if(name=="modify" || name.starts_with("gl_") || name.starts_with("pal4_") ||
               name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=name.npos ||
               (name[0]>='0' && name[0]<='9'))Error("module.private: "+m.key+" "+name);
        }
        return names;
    }
    return {};
}
std::string Missing(std::string_view requirements,const Options& options){
    if(!options.capabilities.contains("fragment"))return "fragment";
    for(const auto& name:List(requirements))if(!options.capabilities.contains(name))return name;
    return {};
}
void ValidateModule(const Module& m){
    CheckName(m.key);
    CheckName(m.owner);
    List(m.capability);
    if(m.source.size()>65536 || m.source.find_first_of("#\0",0,2)!=m.source.npos)
        Error("module.source: "+m.key);
    Split(m);
    PrivateNames(m);
    static const std::set<std::string> fields{"baseColor","uv","lightmap","roughness","metallic","emission","ao"};
    if(m.reads.empty() || m.writes.empty())Error("module.declarations: "+m.key);
    for(const auto& field:m.reads)
        if(!fields.contains(field))Error("module.read: "+m.key+" "+field);
    for(const auto& field:m.writes){
        if(!fields.contains(field) || field=="uv" || field=="lightmap")Error("module.write: "+m.key+" "+field);
        if(m.phase==Phase::grade && field!="baseColor")Error("module.grade: "+m.key+" "+field);
    }
    if(m.phase==Phase::lighting && std::find(m.writes.begin(),m.writes.end(),"baseColor")==m.writes.end())
        Error("module.lighting-output: "+m.key);
}

using Modules=std::vector<const Module*>;
Modules Resolve(std::vector<Module>& modules,const Options& options,Program& program){
    if(modules.size()>64)Error("module.count");
    std::map<std::string,const Module*> active;
    std::set<std::string> seen,lighting;
    for(const auto& m:modules){
        ValidateModule(m);
        if(!seen.insert(m.key).second)Error("module.duplicate: "+m.key);
    }
    if(!options.lighting.empty() && std::none_of(modules.begin(),modules.end(),[&](const auto& m){
        return m.phase==Phase::lighting && m.key==options.lighting;
    }))Error("module.unavailable: "+options.lighting);
    for(auto& m:modules){
        if(m.phase==Phase::lighting && !options.lighting.empty() && m.key!=options.lighting){
            program.disabled.push_back(m.key+" replaced by "+options.lighting);
            continue;
        }
        const auto bodies=Split(m);
        auto missing=Missing(m.capability,options);
        if(bodies.separator!=m.source.npos){
            if(missing.empty())m.source.resize(bodies.separator);
            else {
                const auto unavailable=Missing(bodies.capabilities,options);
                if(unavailable.empty()){
                    program.disabled.push_back(m.key+" needs "+missing+"; using fallback "+bodies.capabilities);
                    // Blank the primary body without shifting source locations.
                    const auto first=m.source.find('\n')+1;
                    for(auto i=first;i<bodies.start;++i)if(m.source[i]!='\n')m.source[i]=' ';
                    missing.clear();
                }else missing+="; fallback needs "+unavailable;
            }
        }
        if(!missing.empty()){
            if(m.required)Error("module.required: "+m.key+" needs "+missing);
            program.disabled.push_back(m.key+" needs "+missing);
            continue;
        }
        if(m.phase==Phase::lighting)lighting.insert(m.key);
        active.emplace(m.key,&m);
    }
    if(lighting.size()>1 && options.lighting.empty()){
        std::string reason="module.exclusive-lighting:";
        for(const auto& key:lighting)reason+=" "+key;
        Error(reason);
    }
    std::sort(program.disabled.begin(),program.disabled.end());

    // Local before/after constraints only apply if both contributions exist.
    // A phase inversion is an error, not an implicit change of the template.
    std::map<std::string,std::set<std::string>> deps;
    for(const auto& [key,m]:active){
        for(const auto& [other,prior]:active)if(prior->phase<m->phase)deps[key].insert(other);
        for(const auto& other:m->before)if(active.contains(other))deps[other].insert(key);
        for(const auto& other:m->after)if(active.contains(other))deps[key].insert(other);
    }
    Modules sorted;
    std::map<std::string,int> marks;
    std::function<void(const std::string&)> visit=[&](const std::string& key){
        if(marks[key]==2)return;
        marks[key]=1;
        for(const auto& prior:deps[key]){
            if(marks[prior]==1)Error("module.cycle: "+key+" <- "+prior);
            visit(prior);
        }
        marks[key]=2;
        program.order.push_back(key);
        program.origins.push_back("mod://"+active.at(key)->owner+"/"+key);
        sorted.push_back(active.at(key));
    };
    for(const auto& pair:active)visit(pair.first);
    return sorted;
}

void Replace(std::string& source,std::string_view needle,const std::string& value){
    const auto pos=source.find(needle);
    if(pos==source.npos || source.find(needle,pos+1)!=source.npos)
        Error("template.anchor: "+std::string(needle));
    source.replace(pos,needle.size(),value);
}
std::string Compose(const Modules& modules,const ForwardTemplate* package=nullptr){
    std::string source=package?package->fragment:kAtomicFragment;
    std::string declarations=R"(
#extension GL_GOOGLE_cpp_style_line_directive : require
struct Surface {
    vec3 baseColor;
    vec2 uv;
    vec3 lightmap;
    float roughness;
    float metallic;
    vec3 emission;
    float ao;
};
struct Parameters {float detail; float wetness; float grade;};
)";
    std::string calls=R"(
    if((state.has_lightmap & 2)!=0){
        vec4 pal4_values=unpackUnorm4x8(uint(state.has_lightmap));
        Parameters p=Parameters(pal4_values.y,pal4_values.z,pal4_values.w);
        Surface s=Surface(pal4_base,uv,pal4_light.rgb,0.7,0.0,vec3(0.0),1.0);
)";
    bool lit=false;
    const auto fallback=[&]{
        if(!lit)calls+="        s.baseColor=s.baseColor*s.lightmap*s.ao+s.emission;\n";
        lit=true;
    };
    for(std::size_t i=0;i<modules.size();++i){
        const auto& m=*modules[i];
        const std::string name="pal4_apply_"+std::to_string(i);
        const auto helpers=PrivateNames(m);
        for(const auto& helper:helpers)declarations+="#define "+helper+" "+name+"_"+helper+"\n";
        declarations+="#define modify "+name+"\n#line 1 \""+m.owner+"/"+m.key+".glsl\"\n"+
                      m.source+"\n#undef modify\n";
        for(const auto& helper:helpers)declarations+="#undef "+helper+"\n";
        if(m.phase==Phase::grade)fallback();
        if(m.phase==Phase::lighting)lit=true;
        // Only declared writes flow from this function to the next one.
        calls+="        { Surface t=s; "+name+"(t,p);\n";
        for(const auto& field:m.writes)calls+="          s."+field+"=t."+field+";\n";
        calls+="        }\n";
    }
    fallback();
    calls+="        out_color.rgb=clamp(s.baseColor,0.0,1.0);\n    }\n";
    if(package){
        const auto pos=source.find("// PAL4_MOD_TYPES");
        if(pos==source.npos)Error("template.anchor: PAL4_MOD_TYPES");
        // The public file has two #line metadata rows after #version.
        const auto line=std::count(source.begin(),source.begin()+pos,'\n');
        Replace(source,"// PAL4_MOD_TYPES",declarations+"#line "+std::to_string(line)+
                " \""+package->owner+"/"+package->key+".frag\"");
    }else{
        const std::string anchor="layout(location=0) in vec4 color;";
        Replace(source,anchor,declarations+"#line 5 \"atomic_basic.frag\"\n"+anchor);
        Replace(source,"if(state.has_lightmap!=0)out_color*=texture(light_tex,light_uv);",R"(
    vec3 pal4_base=out_color.rgb;
    vec4 pal4_light=vec4(1.0);
    if((state.has_lightmap & 1)!=0){
        pal4_light=texture(light_tex,light_uv);
        out_color*=pal4_light;
    })");
    }
    Replace(source,"// PAL4_MOD_LIGHTING",calls);
    return source;
}

// A short filename is not an identity check. Store and compare the complete
// compile request, then verify the payload and repeat SPIR-V validation.
std::uint64_t Index(std::string_view bytes){
    std::uint64_t value=14695981039346656037ull;
    for(unsigned char c:bytes)value=(value^c)*1099511628211ull;
    return value;
}
std::string_view Bytes(const std::vector<std::uint32_t>& words){
    return {reinterpret_cast<const char*>(words.data()),words.size()*sizeof(std::uint32_t)};
}
struct Header {std::uint64_t magic,requestSize,count,checksum;};
constexpr std::uint64_t kMagic=0x314350534b563450ull;
bool Load(Program& program,const std::string& request){
    std::ifstream input(program.cachePath,std::ios::binary);
    Header header{};
    if(!input.read(reinterpret_cast<char*>(&header),sizeof(header)) || header.magic!=kMagic ||
       header.requestSize!=request.size() || header.count<5 || header.count>1024*1024)return false;
    std::string stored(request.size(),'\0');
    if(!input.read(stored.data(),stored.size()) || stored!=request)return false;
    std::vector<std::uint32_t> words(static_cast<std::size_t>(header.count));
    if(!input.read(reinterpret_cast<char*>(words.data()),Bytes(words).size()) ||
       input.peek()!=std::char_traits<char>::eof() || header.checksum!=Index(Bytes(words)))return false;
    try{ValidateAtomic(words);}catch(const std::runtime_error&){return false;}
    program.words=std::move(words);
    return true;
}
void Store(const Program& program,const std::string& request){
    static std::atomic<unsigned> serial{};
    std::error_code ec;
    fs::create_directories(program.cachePath.parent_path(),ec);
    if(ec)return; // read-only caches may not prevent a valid shader from running
    auto temp=program.cachePath;
    temp+=".tmp-"+std::to_string(Clock::now().time_since_epoch().count())+"-"+std::to_string(++serial);
    const auto payload=Bytes(program.words);
    const Header header{kMagic,request.size(),program.words.size(),Index(payload)};
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    if(!out)return;
    out.write(reinterpret_cast<const char*>(&header),sizeof(header));
    out.write(request.data(),request.size());
    out.write(payload.data(),payload.size());
    out.close();
    if(out)fs::rename(temp,program.cachePath,ec);
    if(!out || ec)fs::remove(temp,ec);
}
}

Module ReadModule(std::string_view owner,std::string_view resource,std::string_view source){
    if(source.size()>65536 || !source.starts_with("// @pal4 "))Error("module.header: "+std::string(resource));
    Module m;
    m.key=resource;
    m.owner=owner;
    m.source=source;
    std::istringstream header{std::string(source.substr(0,source.find('\n'))) };
    std::string token;
    header>>token>>token;
    std::set<std::string> keys;
    while(header>>token){
        const auto separator=token.find('=');
        const auto key=token.substr(0,separator);
        if(separator==token.npos || !keys.insert(key).second)Error("module.header: "+m.key+" "+token);
        const auto value=token.substr(separator+1);
        if(key=="stage" && value=="surface")m.phase=Phase::surface;
        else if(key=="stage" && value=="lighting")m.phase=Phase::lighting;
        else if(key=="stage" && value=="grade")m.phase=Phase::grade;
        else if(key=="reads")m.reads=List(value);
        else if(key=="writes")m.writes=List(value);
        else if(key=="before")m.before=List(value);
        else if(key=="after")m.after=List(value);
        else if(key=="capability")m.capability=value;
        else if(key=="private")List(value); // parsed from the signed header when assembling this body
        else if(key=="required" && (value=="true" || value=="false"))m.required=value=="true";
        else Error("module.header: "+m.key+" "+token);
    }
    if(!keys.contains("stage"))Error("module.stage: "+m.key);
    ValidateModule(m);
    return m;
}

std::int32_t PackFlags(bool lightmap,Parameters values){
    const auto unorm=[](float x){
        if(!std::isfinite(x) || x<0.f || x>1.f)Error("parameter.range");
        return static_cast<std::uint32_t>(std::lround(x*255.f));
    };
    return std::bit_cast<std::int32_t>((lightmap?3u:2u)|(unorm(values.detail)<<8)|
        (unorm(values.wetness)<<16)|(unorm(values.grade)<<24));
}

namespace {
Program Build(Program program,const Options& options){
    const std::string request=std::string(kCompilerId)+"\n"+spvSoftwareVersionDetailsString()+"\n"+
                              options.target+"\n"+program.source;
    std::ostringstream key;
    key<<std::hex<<Index(request);
    program.key=key.str();
    if(!options.cache.empty()){
        program.cachePath=options.cache/(program.key+".vkspv");
        std::error_code ec;
        if(fs::is_regular_file(program.cachePath,ec)){
            if(Load(program,request)){
                program.cacheHit=true;
                return program;
            }
            program.cacheRecovered=true;
        }
    }
    const auto started=Clock::now();
    shaderc::Compiler compiler;
    if(!compiler.IsValid())Error("compile: shaderc unavailable");
    shaderc::CompileOptions settings;
    settings.SetTargetEnvironment(shaderc_target_env_vulkan,shaderc_env_version_vulkan_1_0);
    auto result=compiler.CompileGlslToSpv(program.source,shaderc_fragment_shader,"atomic_basic.frag",settings);
    if(result.GetCompilationStatus()!=shaderc_compilation_status_success)Error("compile: "+result.GetErrorMessage());
    program.words.assign(result.cbegin(),result.cend());
    ValidateAtomic(program.words);
    program.compileMs=std::chrono::duration<double,std::milli>(Clock::now()-started).count();
    if(!program.cachePath.empty())Store(program,request);
    return program;
}
}

Program Compile(const std::vector<Module>& modules,const Options& options,const Graph& graph){
    Program program;
    program.plan=Schedule(graph);
    auto selected=modules;
    const auto sorted=Resolve(selected,options,program);
    if(sorted.empty())return program;
    program.source=Compose(sorted);
    return Build(std::move(program),options);
}

ForwardTemplate ReadForward(std::string_view owner,std::string_view key,std::string_view source){
    CheckName(owner);
    CheckName(key);
    if(source.size()>262144 || source.find('\0')!=source.npos ||
       source.find("#include")!=source.npos || source.find("#line")!=source.npos)
        Error("forward.source: "+std::string(owner));
    ForwardTemplate result;
    result.owner=owner;
    result.key=key;
    std::istringstream input{std::string(source)};
    std::string row;
    unsigned number=0;
    bool version=false;
    std::size_t offset=0;
    while(std::getline(input,row)){
        ++number;
        offset+=row.size()+1;
        if(!row.empty() && row.back()=='\r')row.pop_back();
        if(number==1 && (row=="// @pal4-forward atomic-v1 open" || row=="// @pal4-forward atomic-v1 closed")){
            result.open=row.ends_with(" open");
            continue;
        }
        if(number==1)Error("forward.interface: "+result.owner);
        if(row=="#version 450"){
            version=true;
            break;
        }
        std::istringstream fields(row);
        std::string prefix,kind,name,read,write,extra;
        if(!(fields>>prefix>>kind>>name) || prefix!="//")Error("forward.header: "+row);
        CheckName(name);
        if(kind=="@pass" && (fields>>read>>write) && !(fields>>extra)){
            CheckName(read);
            CheckName(write);
            Pass pass{name,{},{{write,"rgba8",1,true}},{}};
            if(read!="-")pass.reads.push_back({read,"rgba8",1,true});
            result.graph.passes.push_back(std::move(pass));
        }else if(kind=="@present" && !(fields>>extra)){
            result.graph.outputs.push_back(name);
        }else Error("forward.header: "+row);
    }
    if(!version || offset>=source.size() || result.graph.outputs.size()!=1)Error("forward.incomplete: "+result.owner);
    if(result.open && (source.find("// PAL4_MOD_TYPES")==source.npos || source.find("// PAL4_MOD_LIGHTING")==source.npos))
        Error("forward.open-anchors: "+result.owner);
    result.fragment=std::string(source.substr(0,offset))+"#extension GL_GOOGLE_cpp_style_line_directive : require\n#line "+
                    std::to_string(number+1)+" \""+result.owner+"/"+result.key+".frag\"\n"+
                    std::string(source.substr(offset));
    return result;
}

Program CompileForward(const ForwardTemplate& forward,const std::vector<Module>& modules,const Options& options){
    Program program;
    program.plan=Schedule(forward.graph);
    if(program.plan.order!=Schedule(LegacyForward()).order || program.plan.slots!=0 ||
       program.plan.order.size()!=forward.graph.passes.size())
        Error("forward.unsupported-plan: "+forward.owner);
    program.origins.push_back("mod://"+forward.owner+"/"+forward.key);
    auto selected=modules;
    const auto sorted=Resolve(selected,options,program);
    if(!sorted.empty() && !forward.open)Error("forward.closed: "+forward.owner);
    program.source=sorted.empty()?forward.fragment:Compose(sorted,&forward);
    return Build(std::move(program),options);
}

void LiveProgram::Stage(const std::vector<Module>& modules,const Options& options,const Graph& graph){
    candidate_.reset();
    candidate_=std::make_shared<const Program>(Compile(modules,options,graph));
}
bool LiveProgram::AtFrame(std::uint64_t frame,const std::function<bool(const Program&)>& install){
    if(frame<=frame_ || !candidate_ || !install)return false;
    frame_=frame;
    auto candidate=std::exchange(candidate_,{});
    if(!install(*candidate))return false;
    active_=std::move(candidate);
    return true;
}
} // namespace pal4::vkmods
