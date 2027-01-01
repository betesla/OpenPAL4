#include "mods.h"
#include "engine_hooks.h"
#include <cstdlib>

namespace {
using namespace pal4::mods;
void expect(bool ok,const char* where) {
    if (!ok) throw std::runtime_error(std::string("engine hook: ")+where);
}
template<class Fn> void reject(const char* code,Fn fn) {
    try { fn(); }
    catch (const ModError& e) {
        if (e.diagnostic.at("code")==code) return;
        throw std::runtime_error(e.diagnostic.dump());
    }
    throw std::runtime_error(std::string("not rejected: ")+code);
}
Json hook(const std::string& key,const char* phase,const char* handler) {
    return {{"target",key},{"phase",phase},{"handler",handler},
            {"fingerprint",sha256("pal4.engine.v1:"+key)}};
}
}

void test_engine_hooks() {
    using namespace pal4::mods;
    const std::string speed="@engine/player::moveSpeed(i32)->i32";
    const std::string wait="@engine/script::waitMs(i32)->i32";
    const std::string ui="@engine/ui::action(i32)->i32";
    const auto profile=Json{{"base","world"},{"enabled",{"test.js","test.wasm"}}};
    auto files=std::make_shared<Library>();
    for (const auto id:{"world","test.js","test.wasm"})
        (*files)[id].manifest={{"id",id},{"role",std::string_view(id)=="world"?"base":"extension"},
                               {"version","1.0.0"},{"digest",sha256(id)}};
    auto& js=files->at("test.js");
    js.manifest["entry"]="src/main.ts";
    js.manifest["provides"]["ui.actions"]={{"version","1.0.0"},{"multi",true},{"methods",{"click"}}};
    js.manifest["hooks"]=Json::array({hook(speed,"before","plus"),hook(speed,"after","plus"),
        hook(wait,"replace","half"),hook(ui,"around","wrap")});
    // VM-level fixtures, not archives: verification and compilation are tested by session.py.
    js.files["dist/main.js"]=R"(function init(){return 0;}
        function plus(v){return v+1;} function half(v){return v>>1;}
        function wrap(v){return modNext(v+2)*2;} function click(v){return v+5;}
        function invalid(v){return v+0.5;} function negative(v){return -1;})";
    for (const auto name:{"plus","half","wrap","click","invalid","negative"})
        js.manifest["functions"].push_back({{"language","ts"},{"name",name},{"fingerprint",sha256(name)},
            {"key",std::string("test.js/main::")+name+"(i32)->i32"}});
    auto& wasm=files->at("test.wasm");
    wasm.manifest["wasm"]="dist/module.wasm";
    wasm.manifest["hooks"]=Json::array({hook(speed,"after","twice")});
    // (func (export "init") (result i32) i32.const 0)
    // (func (export "twice") (param i32) (result i32) local.get 0 i32.const 2 i32.mul)
    constexpr char module[]="\0asm\1\0\0\0\1\x0a\2\x60\0\1\x7f\x60\1\x7f\1\x7f"
        "\3\3\2\0\1\7\x10\2\4init\0\0\5twice\0\1"
        "\x0a\x0e\2\4\0\x41\0\x0b\7\0\x20\0\x41\2\x6c\x0b";
    wasm.files["dist/module.wasm"].assign(module,sizeof(module)-1);
    Runtime host(make_guest);
    expect(host.engine_request({{"op","engine.list"}}).contains(wait),"enumeration");
    host.activate(files,profile,"first");
    auto invoke=[&](const std::string& key,Json value) {
        return host.engine_request({{"op","engine.call"},{"key",key},{"value",value}});
    };
    auto result=invoke(speed,10);
    expect(result.at("result")==24 && result.at("trace").size()==3,"before JS, after JS + Wasm");
    expect(host.status().at("engineHits").empty(),"probe is not gameplay");
    expect(invoke(wait,501).at("result")==250,"replace");
    Json action={{"op","ui.action"},{"owner","test.js"},{"handler","click"},{"value",3}};
    expect(host.engine_request(action).at("result")==15,"around and UI callback");
    action["handler"]="plus";
    reject("service.method",[&]{host.engine_request(action);});
    action["owner"]="world";
    reject("service.unavailable",[&]{host.engine_request(action);});
    reject("hook.target",[&]{invoke("0x04001234",3);});
    reject("request.invalid",[&]{invoke(speed,0.5);});
    reject("request.invalid",[&]{invoke(speed,UINT64_MAX);});
    reject("engine.range",[&]{invoke(wait,-1);});
    auto reordered=profile;
    reordered["hookOrder"][speed]["after"]={"test.wasm/twice","test.js/plus"};
    host.begin_action();
    host.activate(files,reordered,"second");
    expect(host.engine_int(speed,10)==24,"action pin");
    host.end_action(true);
    expect(host.engine_int(speed,10)==23,"manual order");
    expect(host.status().at("engineHits").at(speed).at("count")==1,"new generation hit");
    auto bad=std::make_shared<Library>(*files);
    auto& hooks=bad->at("test.js").manifest["hooks"];
    hooks[0].erase("fingerprint");
    reject("hook.fingerprint",[&]{host.activate(bad,profile,"missing");});
    hooks[0]=hook(speed,"before","plus");
    hooks[0]["fingerprint"]=sha256("stale");
    reject("hook.fingerprint",[&]{host.activate(bad,profile,"stale");});
    hooks[0]=hook(speed,"before","plus");
    hooks[0]["target"]="@engine/raw::address(i32)->i32";
    reject("hook.target",[&]{host.activate(bad,profile,"address");});
    hooks[0]=hook(speed,"before","init");
    reject("GUEST_HANDLER",[&]{host.activate(bad,profile,"arity");});
    expect(host.engine_int(speed,10)==23,"rejected generation preserved");
    hooks[0]=hook(speed,"before","plus");
    hooks.push_back(hook(wait,"replace","plus"));
    reject("replacement.choice",[&]{resolve(catalog(*bad),profile);});
    auto selected=profile;
    selected["replacements"][wait]="test.js/plus";
    host.activate(bad,selected,"selected");
    expect(host.engine_int(wait,50)==51,"explicit replace");
    auto failed=std::make_shared<Library>(*files);
    failed->at("test.js").manifest["hooks"][1]["handler"]="invalid";
    failed->at("test.js").manifest["hooks"][2]["handler"]="negative";
    host.activate(failed,profile,"invalid");
    expect(invoke(speed,10).at("result")==10 && invoke(speed,20).contains("fallback"),"discard partial chain");
    expect(invoke(wait,100).at("fallback").at("code")=="engine.range","reject invalid output");
    host.activate(files,profile,"restored");
    expect(host.engine_int(speed,10)==24,"new generation clears failure");
    // Pinned engine fixture: compiler flags, addresses and function bodies
    // cannot be consulted when the signed package is resolved.
    const std::string offset="@engine/native::7fb20c031a359fe7.arg0(i32)->i32";
    const std::string replace="@engine/native::7fb20c031a359fe7.replace(i32)->i32";
    if(const auto site=native_site(offset);!site.is_null()) {
        auto combo=std::make_shared<Library>(*files);
        auto& handlers=combo->at("test.js").manifest["hooks"];
        handlers[0]=hook(offset,"before","plus");
        reject("hook.fingerprint",[&]{resolve(catalog(*combo),profile);});
        handlers[0]["fingerprint"]=site.at("fingerprint");
        handlers[1]=hook(replace,"before","half");
        handlers[1]["fingerprint"]=native_site(replace).at("fingerprint");
        reject("hook.phase",[&]{resolve(catalog(*combo),profile);});
        handlers[1]["phase"]="replace";
        auto& tail=combo->at("test.wasm").manifest["hooks"][0];
        tail["target"]=offset;
        tail["fingerprint"]=site.at("fingerprint");
        host.activate(combo,profile,"native");
        expect(host.engine_int(offset,4)==10,"native TS then Wasm");
        bool handled=false;
        expect(host.engine_int(replace,0,nullptr,&handled)==0 && handled,"valid zero replacement");
        combo=std::make_shared<Library>(*combo);
        combo->at("test.js").manifest["hooks"][1]["handler"]="invalid";
        host.activate(combo,profile,"native-invalid");
        expect(host.engine_int(replace,0,nullptr,&handled)==0 && !handled,"throw or invalid replacement cannot suppress original");
    }
    // Optional SDK-selected sites: a normal non-woven test build has neither.
    // The test uses a real VM and resolver, not addresses or product-specific IDs.
    if(const char* keys=std::getenv("PAL4_P15_FRAMES")){
        const auto targets=Json::parse(keys);
        unsigned generation=0;
        auto verify=[&](const char* policy,const char* phase,const char* code,
                        bool success,unsigned calls,unsigned returns,bool old=false){
            const auto key=targets.at(policy).get<std::string>();
            auto site=native_site(key);
            expect(!site.is_null() && site.at("returnPolicy")==policy,"missing P15 site");
            auto trial=std::make_shared<Library>(*files);
            auto& ext=trial->at("test.js");
            auto spec=hook(key,phase,"checkFrame");
            spec["fingerprint"]=old ? site.at("observerFingerprints").at(0) : site.at("fingerprint");
            ext.manifest["hooks"]=Json::array({spec});
            ext.manifest["functions"].push_back({{"language","ts"},{"name","checkFrame"},
                {"fingerprint",sha256(code)},{"key","test.js/main::checkFrame(i32)->i32"}});
            ext.files["dist/main.js"]+=std::string("\nfunction checkFrame(t){")+code+";return t;}";
            ext.manifest["digest"]=sha256(ext.files["dist/main.js"]);
            if(old && std::string_view(phase)=="around"){
                reject("hook.fingerprint",[&]{resolve(catalog(*trial),profile);});
                return;
            }
            if(std::string_view(policy)=="original-only" && std::string_view(phase)=="replace"){
                reject("hook.phase",[&]{resolve(catalog(*trial),profile);});
                return;
            }
            host.activate(trial,profile,"p15-"+std::to_string(++generation));
            unsigned hits{},writes{};
            bool ok=host.engine_frame(key,[&](const Json& command)->Json{
                const auto op=command.at("op");
                if(op=="original")++hits;
                else if(op=="return"){
                    ++writes;
                    expect(command.at("value")==false,"only empty may be constructed");
                }else if(op=="result")return true;
                else expect(op=="complete","unknown frame command");
                return nullptr;
            });
            expect(ok==success && hits==calls && writes==returns,code);
        };
        verify("original-only","after","",true,1,0,true);
        verify("original-only","around","",false,0,0,true);
        verify("original-only","replace","",false,0,0);
        verify("original-only","around","modNext(t)",true,1,0);
        verify("original-only","around","modFrame(t,{op:'original'})",true,1,0);
        verify("original-only","around","",false,0,0);
        verify("original-only","around","modNext(t);modFrame(t,{op:'next'})",false,1,0);
        verify("original-only","after","modFrame(t,{op:'return',value:false})",false,1,0);
        verify("presence-or-empty","replace","modFrame(t,{op:'return',value:false})",true,0,1);
        verify("presence-or-empty","replace","modFrame(t,{op:'return',value:true})",false,0,0);
        verify("presence-or-empty","around","modNext(t);modFrame(t,{op:'return',value:false})",true,1,1);
    }
    host.activate(files,{{"base","world"},{"enabled",Json::array()}},"off");
    expect(host.engine_int(speed,10)==10,"disabled");
    host.deactivate();
    reject("runtime.inactive",[&]{invoke(speed,10);});
    constexpr double exact=.012345678;
    expect(EngineMilli<EnginePoint::WaitMs>(exact)==exact,"headless precision");
    dispatchEngine=[](EnginePoint,int32_t x) noexcept { return x*2; };
    expect(EngineMilli<EnginePoint::MoveSpeed>(2.5f)==5.f,"movement conversion");
    expect(EngineMilli<EnginePoint::WaitMs>(.25)==.5,"delay conversion");
    dispatchEngine=nullptr;
}
