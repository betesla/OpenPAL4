#include "render/vulkan/mods/compiler.h"
#include "render/vulkan/mods/forward.h"
#include "render/vulkan/mods/post_graph.h"
#include "app/mods/post_binding.h"
#include "render/vulkan/mods/stage_catalog.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#ifdef _MSC_VER
#pragma comment(lib,"Psapi.lib")
#endif
#else
#include <sys/resource.h>
#endif

namespace {
namespace fs=std::filesystem;
using namespace pal4::vkmods;
using Names=std::vector<std::string>;
std::uint64_t PeakBytes(){
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS memory{};
    if(!GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory)))return 0;
    return memory.PeakWorkingSetSize;
#else
    rusage usage{};
    if(getrusage(RUSAGE_SELF,&usage)!=0)return 0;
#ifdef __APPLE__
    return usage.ru_maxrss;
#else
    return static_cast<std::uint64_t>(usage.ru_maxrss)*1024;
#endif
#endif
}
void Check(bool ok,std::string_view why){
    if(!ok)throw std::runtime_error(std::string(why));
}
void Reject(const std::function<void()>& operation,std::string_view reason){
    try {operation();}
    catch(const std::exception& e){
        if(std::string_view(e.what()).find(reason)==std::string_view::npos)
            throw std::runtime_error("expected "+std::string(reason)+" but got "+e.what());
        std::cout<<"expected diagnostic: "<<e.what()<<'\n';
        return;
    }
    throw std::runtime_error("expected failure: "+std::string(reason));
}
void PostGraphTest(const fs::path& root){
    const auto read=[&](std::string owner,std::string id){
        std::ifstream source(root/owner/"shaders"/(id+".glsl"),std::ios::binary);
        Check(source.good(),"post source not found");
        return PostSource{"render/pass/"+id,owner,std::string(std::istreambuf_iterator<char>{source},{})};
    };
    std::vector<PostSource> files;
    for(auto id:{"composite","vertical","horizontal","highlights"})files.push_back(read("demo.bloom",id));
    auto graph=CompilePostGraph(files);
    Check(graph && graph->plan.order==Names{"highlights","horizontal","vertical","composite"} &&
          graph->formats.size()==3 && graph->plan.barriers.size()==3,"post dependency graph");
    const auto& p=graph->passes;
    Check(!graph->vertex.empty() && !p[0].fragment.empty() && p[0].output==p[2].output &&
          p[1].output!=p[0].output && p[3].inputs==std::vector<std::size_t>{0,p[2].output} &&
          !p[3].output && p[3].parameters[0]==.36f,"post lifetime, sampled images or push constants");
    files[0]=read("demo.halation","composite");
    auto alt=CompilePostGraph(files);
    Check(alt->plan.order==graph->plan.order && alt->passes.back().fragment!=p.back().fragment &&
          alt->passes.back().origin=="demo.halation/render/pass/composite","post replacement");
    PublishPostGraph(alt);
    const auto revision=PostGraphStatus().revision;
    auto pass=[](std::string id,std::string header,
                 std::string body="vec4 effect(vec2 uv){return texture(source0,uv);}"){
        return PostSource{"render/pass/"+id,"test.post","// @pass "+header+"\n"+body};
    };
    const auto a=pass("a","reads=scene writes=x format=rgba16f");
    const auto b=pass("b","reads=scene writes=y before=a");
    const auto end=pass("end","reads=x,y writes=display after=b");
    const auto branch=CompilePostGraph({end,b,a});
    Check(branch->plan.order==Names{"b","a","end"} && branch->formats.at(branch->passes[1].output)=="rgba16f",
          "post ordering or half-float slot");
    Reject([&]{CompilePostGraph({end,a});},"missing-input");
    Reject([&]{CompilePostGraph({end,a,b,pass("c","reads=scene writes=y")});},"multiple-writers");
    Reject([&]{CompilePostGraph({end,a,pass("b","reads=scene writes=y after=end")});},"cycle");
    const auto invalid=[&](std::string body,std::string_view reason){
        Reject([&]{CompilePostGraph({pass("bad","reads=scene writes=display",body)});},reason);
    };
    invalid("layout(set=1) uniform sampler2D bad;","forbidden");
    invalid("vec4 effect(vec2 uv){while(true){}return vec4(0);}","forbidden");
    invalid("#define X 0","source:");
    invalid("vec4 effect(vec2 uv){return texture(source1,uv);}","compile:");
    Check(PostGraphStatus().revision==revision && detail::CurrentPostRequest().graph==alt,"post failed publication");
    const auto compiler=pal4::mods::PostCompiler();
    const auto hot=[&](const std::vector<PostSource>& sources,bool publish,std::string_view failure={}){
        std::vector<pal4::mods::PostInputV1> bytes;
        for(const auto& s:sources)bytes.push_back({s.key.c_str(),s.owner.c_str(),s.glsl.data(),s.glsl.size()});
        char error[2048]{};
        auto* ticket=compiler.prepare(bytes.data(),bytes.size(),error,sizeof(error));
        const bool staged=ticket!=nullptr;
        const bool unchanged=PostGraphStatus().revision==revision && detail::CurrentPostRequest().graph==alt;
        if(ticket)compiler.finish(ticket,publish);
        Check(unchanged,"post preparation mutated publication");
        Check(staged==failure.empty() && std::string_view(error).find(failure)!=std::string_view::npos,
              "post compilation receipt");
    };
    hot({end,a,b},false); // plan without publication
    hot({end,a},true,"missing-input");
    hot({end,a,pass("b","reads=scene writes=y after=end")},true,"cycle");
    hot({pass("bad","reads=scene writes=display","vec4 effect(vec2 uv){return texture(source1,uv);}")},true,"compile:");
    hot({end,a,b},true);
    Check(PostGraphStatus().revision==revision+1 && detail::CurrentPostRequest().graph->plan.order==branch->plan.order,
          "post candidate not published once");
    PublishPostGraph(CompilePostGraph({}));
    Check(!detail::CurrentPostRequest().graph && PostGraphStatus().origins.empty(),"post unload");
}
Module Read(const fs::path& root,const std::string& id){
    std::ifstream file(root/("demo."+id)/"shaders"/(id+".glsl"),std::ios::binary);
    Check(file.good(),"author source not found");
    const std::string source(std::istreambuf_iterator<char>{file},{});
    return ReadModule("demo."+id,"shader/"+id,source);
}
void ForwardTest(const fs::path& root,const Options& options,const std::vector<Module>& modules){
    const auto read=[](const fs::path& path){
        std::ifstream file(path,std::ios::binary);
        Check(file.good(),"missing forward program");
        return std::string(std::istreambuf_iterator<char>{file},{});
    };
    const auto base=read(root.parent_path()/"combat/pal4.base/content/forward.frag");
    const auto dusk=read(root/"demo.dusk/content/forward.frag");
    auto official=ReadForward("pal4.base","shader/forward",base);
    auto thirdParty=ReadForward("demo.dusk","shader/forward",dusk);
    const auto first=CompileForward(official,{},options);
    const auto replacement=CompileForward(thirdParty,{},options);
    Check(first.plan.slots==0 && first.plan.temporaries.empty() && first.order.empty() &&
          first.plan.order==Schedule(LegacyForward()).order && first.words!=replacement.words &&
          first.key!=replacement.key && first.origins==Names{"mod://pal4.base/shader/forward"} &&
          replacement.origins==Names{"mod://demo.dusk/shader/forward"},"whole-program provider not replaced");
    const auto warmed=CompileForward(official,{},options);
    Check(warmed.cacheHit && warmed.words==first.words,"base cache not reversible");
    const auto combo=CompileForward(official,modules,options);
    const auto otherCombo=CompileForward(thirdParty,modules,options);
    Check(combo.words!=first.words && combo.words!=otherCombo.words && combo.origins.size()==5 &&
          otherCombo.origins.front()==replacement.origins.front(),"modules detached from provider");
    // A global candidate retains every signed origin and is distinct from the
    // untouched default; low capabilities reject required stages as a group.
    Check(!combo.order.empty() && combo.plan.order==first.plan.order && combo.key!=first.key,
          "global composition lost its complete base program");
    auto unavailable=options;unavailable.capabilities.clear();
    auto required=modules.front();required.required=true;required.capability="fragment";
    Reject([&]{CompileForward(official,{required},unavailable);},"module.required");
    auto optional=required;optional.required=false;
    const auto degraded=CompileForward(official,{optional},unavailable);
    Check(degraded.order.empty() && degraded.disabled.size()==1 && !degraded.words.empty(),
          "optional stage did not fall back to signed base");
    Reject([&]{ReadForward("broken","shader/forward","// @pal4-forward atomic-v2 open\n");},"forward.interface");
    auto closed=base;
    closed.replace(closed.find("atomic-v1 open"),14,"atomic-v1 closed");
    auto privateLayout=ReadForward("closed","shader/forward",closed);
    Check(!CompileForward(privateLayout,{},options).words.empty(),"closed whole shader rejected");
    Reject([&]{CompileForward(privateLayout,modules,options);},"forward.closed");
    auto missing=base;
    missing.replace(missing.find("opaque transparent"),6,"missing");
    Reject([&]{CompileForward(ReadForward("broken","shader/forward",missing));},"missing-input");
    auto bad=base;
    bad.replace(bad.find("set=1"),5,"set=7");
    Reject([&]{CompileForward(ReadForward("broken","shader/forward",bad));},"render.layout: unexpected descriptor set=7");
    auto early=base;
    early.insert(early.find("void main()"),"layout(early_fragment_tests) in;\n");
    Reject([&]{CompileForward(ReadForward("broken","shader/forward",early));},"unexpected fragment execution mode");
    auto wide=base;
    wide.insert(wide.find("// PAL4_MOD_LIGHTING"),"out_color.r=float(double(out_color.r)*double(1.25));\n");
    Reject([&]{CompileForward(ReadForward("broken","shader/forward",wide));},"unsupported device capability");
    auto syntax=base;
    syntax+="\nBROKEN_FORWARD\n";
    Reject([&]{CompileForward(ReadForward("demo.syntax","shader/forward",syntax));},"demo.syntax/shader/forward.frag:");
    std::cout<<"S8 forward provider="<<first.origins.front()<<" replacement="<<replacement.origins.front()
             <<" slots="<<first.plan.slots<<" cold_ms="<<first.compileMs<<" warm_ms="<<warmed.compileMs<<'\n';
}

void GraphTest(){
    const auto legacy=Schedule(LegacyForward());
    Check(legacy.slots==0 && legacy.temporaries.empty() && legacy.barriers.empty() &&
          legacy.order==Names{"forward.opaque","forward.transparent","forward.effects","forward.ui"},
          "legacy path adds work");
    Resource normal{"normal","rgba8"},depth{"depth","d32"},ao{"ao","r8"},blur{"blur","r8"};
    Resource lit{"lit","rgba8"},display{"display","rgba8",1,true};
    Graph graph{{depth},{
        {"display",{lit},{display},{}},
        {"shade",{blur},{lit},{}},
        {"blur",{ao},{blur},{}},
        {"estimate",{normal,depth},{ao},{}},
        {"normal",{},{normal},{}},
        {"unused",{},{{"unused","rgba16f"}},{}}
    },{"display"}};
    const auto plan=Schedule(graph);
    Check(plan.order==Names{"normal","estimate","blur","shade","display"} &&
          plan.temporaries.size()==4 && plan.barriers.size()==4 && plan.slots==3,
          "graph dependency chain, barriers or culling");
    Check(plan.temporaries[0].slot==plan.temporaries[3].slot &&
          plan.temporaries[0].last<plan.temporaries[3].first &&
          plan.temporaries[1].slot!=plan.temporaries[2].slot,"lifetime aliasing");
    auto broken=graph;
    broken.outputs.push_back("display");
    Reject([&]{Schedule(broken);},"duplicate-output: display");
    broken=graph;
    broken.passes[0].reads.push_back(lit);
    Reject([&]{Schedule(broken);},"duplicate-input: display <- lit");
    broken=LegacyForward();
    broken.passes[3].reads.push_back(broken.passes[0].writes.front());
    Reject([&]{Schedule(broken);},"stale-main: forward.ui <- opaque");
    broken=LegacyForward();
    broken.passes[3].writes.front().samples=2;
    Reject([&]{Schedule(broken);},"main-format: forward.ui");
    broken=LegacyForward();
    broken.outputs.insert(broken.outputs.begin(),"opaque");
    Reject([&]{Schedule(broken);},"stale-output: opaque");
    broken=LegacyForward();
    broken.passes[3].reads.clear();
    broken.passes[3].after.push_back("forward.effects");
    Reject([&]{Schedule(broken);},"main-branch: forward.ui");
    broken=graph;
    broken.passes[4].reads.push_back(blur);
    Reject([&]{Schedule(broken);},"cycle: normal <- blur <- blur");
    broken=graph;
    broken.passes[5].after={"unused"};
    Reject([&]{Schedule(broken);},"cycle: unused");
    broken=graph;
    broken.external.clear();
    Reject([&]{Schedule(broken);},"missing-input: estimate <- depth");
    broken=graph;
    broken.passes[4].writes.push_back(ao);
    Reject([&]{Schedule(broken);},"multiple-writers: ao");
    broken=graph;
    broken.passes[3].reads[0].samples=4;
    Reject([&]{Schedule(broken);},"format-or-samples: estimate <- normal");
    graph.passes[1].reads.clear();
    Check(Schedule(graph).order==Names{"shade","display"},"dead AO chain retained");
}
void CatalogTest(const fs::path& root,const Options& options,const std::vector<Module>& original){
    // This fixture exercises lock coherence after trust verification. Actual
    // signatures and winning providers are handled by S1, not this renderer.
    struct Content {
        std::string package,author,digest,lock,text;
        std::uint64_t generation=9;
    };
    std::vector<StageRef> entries{{"shader/target","demo.detail","target"},{"shader/forward","pal4.base","base"},
                                 {"story/entry","demo.trial","story"}};
    std::map<std::string,Content> data;
    auto include=[&](std::string key,std::string owner,std::string source){
        const auto digest=owner+"-digest";
        entries.push_back({key,owner,digest});
        data.emplace(key,Content{owner,"fixture",digest,"configuration",std::move(source)});
    };
    for(const auto& m:original)include(m.key,m.owner,m.source);
    for(std::string name:{"rim","mark"}){
        std::ifstream f(root/"demo.rune/shaders"/(name+".glsl"),std::ios::binary);
        Check(f.good(),"missing third-party shader source");
        include("shader/demo.rune/"+name,"demo.rune",std::string(std::istreambuf_iterator<char>{f},{}));
    }
    const auto fetch=[&](const std::string& key)->std::optional<Content>{return data.at(key);};
    auto catalog=[&]{return ReadStages(entries,"configuration",9,fetch);};
    const auto modules=catalog();
    Check(modules.size()==6,"custom stage keys discarded");
    const auto full=Compile(modules,options);
    Check(full.order.size()==6 && full.order.back()=="shader/demo.rune/mark" &&
          full.source.find("fwidth(edge)")!=std::string::npos && full.disabled.empty(),
          "high tier or private helpers lost");
    auto restricted=options;
    LimitCapabilities(restricted,"fragment,not-a-device-capability");
    Check(restricted.capabilities==std::set<std::string>{"fragment"},"quality mask granted unsupported feature");
    const auto low=Compile(modules,restricted);
    Check(low.order==Names{"shader/wet","shader/grade","shader/demo.rune/mark"} && low.disabled.size()==4 &&
          low.key!=full.key && low.source.find("fwidth(")==std::string::npos &&
          low.source.find("vec3(0.025, 1.0, 0.94)")!=std::string::npos,
          "fallback dropped the marked-door cue or leaked derivative calls");
    std::reverse(entries.begin(),entries.end());
    Check(Compile(catalog(),restricted).cacheHit && Compile(catalog(),options).cacheHit,"unstable resource order");
    auto& mark=data.at("shader/demo.rune/mark");
    mark.generation++;
    Reject(catalog,"catalog.stale: shader/demo.rune/mark");
    mark.generation--;
    mark.package="wrong-provider";
    Reject(catalog,"catalog.stale: shader/demo.rune/mark");
    mark.package="demo.rune";
    mark.digest="stale-package";
    Reject(catalog,"catalog.stale: shader/demo.rune/mark");
    mark.digest="demo.rune-digest";
    mark.lock="stale-lock";
    Reject(catalog,"catalog.stale: shader/demo.rune/mark");
    mark.lock="configuration";
    entries.push_back(entries.front());
    Reject(catalog,"catalog.duplicate: shader/demo.rune/mark");
    entries.pop_back();
    auto malformed=mark.text;
    malformed.replace(malformed.find("required=false"),14,"required=true");
    Reject([&]{ReadModule("demo.rune","shader/demo.rune/mark",malformed);},"module.fallback");
    mark.text+="\nvoid mistake(){ UNKNOWN_FALLBACK_TOKEN; }\n";
    Check(Compile(catalog(),options).cacheHit,"inactive fallback source invalidated primary");
    Reject([&]{Compile(catalog(),restricted);},"demo.rune/shader/demo.rune/mark.glsl:");
    LimitCapabilities(restricted,"");
    Reject([&]{Compile(modules,restricted);},"module.required: shader/grade");
}
void CompilerTest(const fs::path& root,const fs::path& scratch){
    Check(ValidateStageSelection({}).scope=="slot","legacy scope changed");
    Check(ValidateStageSelection({"global","shader/lighting"}).lighting=="shader/lighting","global selection ignored");
    Reject([]{ValidateStageSelection({"unknown",""});},"invalid scope");
    Reject([]{ValidateStageSelection({"global","shader/forward"});},"invalid lighting key");
    auto detail=Read(root,"detail"),wet=Read(root,"wet"),grade=Read(root,"grade"),lighting=Read(root,"lighting");
    std::vector<Module> all{grade,wet,lighting,detail};
    Options options;
    options.cache=scratch/("run-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ForwardTest(root,options,all);
    CatalogTest(root,options,all);
    const auto cold=Compile(all,options);
    Check(!cold.cacheHit && !cold.cacheRecovered && cold.compileMs>0 && fs::exists(cold.cachePath),
          "cold compiler or persistence missing");
    Check(cold.words.size()>5 && cold.words[0]==0x07230203u && cold.plan.slots==0 &&
          cold.order==Names{"shader/detail","shader/wet","shader/lighting","shader/grade"},
          "SPIR-V composition order");
    ValidateAtomic(cold.words);
    Check(cold.origins==Names{"mod://demo.detail/shader/detail","mod://demo.wet/shader/wet",
          "mod://demo.lighting/shader/lighting","mod://demo.grade/shader/grade"},"module provenance");
    auto damaged=cold.words;
    damaged.resize(damaged.size()/2);
    Reject([&]{ValidateAtomic(damaged);},"render.layout");
    Check(PackFlags(false,{0,0,0})==2 && static_cast<std::uint32_t>(PackFlags(true,{1,1,1}))==0xffffff03u &&
          static_cast<std::uint32_t>(PackFlags(false,{0,0.5f,0}))==0x00800002u,"dynamic uniform packing");
    Reject([]{PackFlags(true,{0,0,std::numeric_limits<float>::infinity()});},"parameter.range");
    std::reverse(all.begin(),all.end());
    const auto warm=Compile(all,options);
    Check(warm.cacheHit && !warm.cacheRecovered && warm.words==cold.words && warm.compileMs==0 &&
          warm.key==cold.key,"parameters or import order disturbed shader cache");
    {
        std::fstream file(cold.cachePath,std::ios::binary|std::ios::in|std::ios::out);
        file.seekp(-1,std::ios::end);
        file.put(static_cast<char>(0xee));
        Check(file.good(),"failed to inject cache damage");
    }
    const auto recovery=Compile(all,options);
    Check(!recovery.cacheHit && recovery.cacheRecovered && recovery.words==cold.words &&
          Compile(all,options).cacheHit,"damaged cache not replaced");
    std::ofstream(cold.cachePath,std::ios::binary|std::ios::trunc)<<"truncated";
    Check(Compile(all,options).cacheRecovered && Compile(all,options).cacheHit,"truncated cache not replaced");
    auto otherTarget=options;
    otherTarget.target="vk1.0/atomic-v1/rgba8/4x";
    Check(Compile(all,otherTarget).key!=cold.key,"sample count did not invalidate");
    auto first=detail;
    first.key="shader/zz";
    first.before={wet.key};
    Check(Compile({wet,first},options).order==Names{first.key,wet.key},"explicit local reordering");
    auto cyclic=detail;
    cyclic.after={wet.key};
    Reject([&]{Compile({wet,cyclic},options);},"module.cycle");
    Reject([&]{Compile({detail,detail},options);},"module.duplicate");
    auto alternative=lighting;
    alternative.key="shader/other";
    alternative.owner="demo.other";
    Reject([&]{Compile({lighting,alternative},options);},"exclusive-lighting");
    auto choice=options;
    choice.lighting=alternative.key;
    const auto chosen=Compile({lighting,alternative},choice);
    Check(chosen.order==Names{alternative.key} && chosen.disabled.size()==1,"lighting selection ignored");
    alternative.capability="not-available";
    Check(Compile({lighting,alternative},choice).words.empty(),"missing chosen lighting silently enabled another provider");
    alternative.required=true;
    choice.lighting=lighting.key;
    Check(Compile({lighting,alternative},choice).order==Names{lighting.key},"unselected replacement required a capability");
    auto low=options;
    low.capabilities={"fragment"};
    const auto fallback=Compile(all,low);
    Check(fallback.disabled.size()==2 && fallback.order==Names{wet.key,grade.key} &&
          !fallback.words.empty() && fallback.key!=cold.key,"optional fallback incorrect");
    Check(Compile({detail},low).words.empty() && Compile({}).words.empty(),"stock fallback compiled a variant");
    low.capabilities.clear();
    Reject([&]{Compile({grade},low);},"module.required: shader/grade");
    Reject([]{ReadModule("demo.bad","shader/bad","// @pal4 stage=grade reads=baseColor writes=uv capability=fragment\n");},
           "module.write: shader/bad");
    auto wrong=wet;
    wrong.source=wrong.source.substr(0,wrong.source.find('\n'))+R"(
layout(set=7,binding=0) uniform sampler2D unexpected;
void modify(inout Surface s, Parameters p) {s.baseColor=texture(unexpected,s.uv).rgb;}
)";
    Reject([&]{Compile({wrong},options);},"render.layout: unexpected descriptor set=7");
    LiveProgram live;
    live.Stage(all,options);
    Check(live.AtFrame(1,[](const Program& p){return p.cacheHit;}) && live.Active(),"initial publish");
    auto held=live.Active();
    auto broken=wet;
    broken.source=broken.source.substr(0,broken.source.find('\n'))+"\nvoid modify(inout Surface s, Parameters p){ BROKEN_WET; }\n";
    live.Stage({grade},options);
    Reject([&]{live.Stage({broken},options);},"demo.wet/shader/wet.glsl:2:");
    Check(!live.AtFrame(2,[](const Program&){return true;}) && live.Active()==held,"stale candidate survived");
    live.Stage({grade},options);
    Check(!live.AtFrame(2,[](const Program&){return false;}) && live.Active()==held,"failed install published");
    live.Stage({grade},options);
    Check(!live.AtFrame(2,[](const Program&){return true;}) && live.AtFrame(3,[](const Program&){return true;}) &&
          held->words==cold.words && live.Active()!=held,"unsafe frame boundary or old resource freed");
    std::cout<<"shaderc SPIR-V words="<<cold.words.size()<<" key="<<cold.key<<" cold_ms="<<cold.compileMs
             <<" warm_compile_ms="<<warm.compileMs<<" recovered_ms="<<recovery.compileMs
             <<" legacy_temp_slots="<<cold.plan.slots<<" test_peak_bytes="<<PeakBytes()<<'\n';
}
}
int main(int argc,char** argv){
    try{
        Check(argc==3,"usage: pal4_mod_render_tests <tools/mods/render> <temporary-cache>");
        GraphTest();
        PostGraphTest(argv[1]);
        CompilerTest(argv[1],argv[2]);
        std::cout<<"S6.2-S6.3 render graph and compiler contracts passed\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
