#include "core/characters/monster_scene_interaction.h"
#include "core/characters/monster_scene_scripts.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void Reject(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Check(rejected,"expected failure");}
struct Host final:IScriptContextServices {ScriptResponse Invoke(const ScriptRequest&) override{return {{},true};}};
void Word(std::vector<std::uint8_t>& b,std::uint32_t n){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(n>>(8*i)));}
void Text(std::vector<std::uint8_t>& b,std::string_view s){Word(b,static_cast<std::uint32_t>(s.size()));b.insert(b.end(),s.begin(),s.end());}
void Function(std::vector<std::uint8_t>& b,std::string_view name,int id){Text(b,name);b.push_back(0);Word(b,69);Text(b,"");b.insert(b.end(),4,0);Word(b,0);Word(b,static_cast<std::uint32_t>(id));Word(b,6);b.push_back(13);b.insert(b.end(),2,0);Word(b,0);Word(b,0);Text(b,"");Word(b,0);}
std::vector<std::uint8_t> Fixture(){std::vector<std::uint8_t> b(4);for(int i=0;i<4;++i)Word(b,0);Function(b,"@init",-1);Function(b,"@exit",-1);Word(b,1);Function(b,"Encounter",0);Word(b,0);Word(b,0);const auto size=static_cast<std::uint32_t>(b.size()-4);for(unsigned i=0;i<4;++i)b[i]=static_cast<std::uint8_t>(size>>(i*8));return b;}
}
int main(){try {
    ScriptGlobals globals{};ScriptStack stack(globals);Host host;ActorController controller;
    stack.Compile("external",R"(void External(){giPlayMovie("test");global_mvar=1;})");
    bool cancel_allowed=false;unsigned starts=0,missing=0,activations=0,removals=0;
    MonsterSceneScripts scripts(stack,host,[&](ScriptToken){return cancel_allowed;});const auto bytes=Fixture();
    MonsterChapterInteraction service({controller,stack,[]{return std::string("PAL4-script:[M01_1]");},
        [&](std::string_view name){++starts;return scripts.Push("M01","1",name,bytes);},
        [&](std::string_view){++missing;},[&](auto manager,auto flag){Check(manager==42 && flag==0x40000000,"activation arguments");++activations;},
        [&](auto manager){Check(manager==42,"movement owner");++removals;}});
    Reject([&]{(void)service.PlayerControlBusy();});
    Check(stack.Push("external","void External()",host).has_value(),"external function");
    Check(stack.Tick(0)==ScriptState::suspended,"external wait");const auto token=*stack.Pending();
    const auto request=[&](const char* function){service.InitializeScripts();const auto path=service.ArenaScriptPath();
        Check(!service.ScriptCached(path+"["+function+"]"),"unexpected cache");
        const auto id=service.CreateInterpreter(path,path+"["+function+"]",function);
        if(service.ExecuteInterpreter(id)){service.HandleInterpreterError(id);service.ReleaseInterpreter(id);}
        else service.ShowMissingScriptError();service.CleanupScripts();};
    request("Missing");
    Check(stack.Pending()==token && stack.Depth()==1 && missing==1,"missing entry changed wait");
    Reject([&]{request("Encounter");});service.CleanupScripts();
    Check(stack.Pending()==token && stack.Depth()==1,"uncancellable wait changed");
    cancel_allowed=true;request("Encounter");
    Check(!stack.Complete(token) && stack.Depth()==2,"stale token accepted");
    service.InitializeScripts();const auto path=service.ArenaScriptPath();
    Check(service.ScriptCached(path+"[Encounter]"),"active encounter cache missing");service.CleanupScripts();
    Check(stack.Tick(0)==ScriptState::finished && scripts.RetireFinished(),"queued encounter did not execute");
    service.ReactivateManager(42,0x40000000);service.RestoreRenderCallback(42);
    Check(starts==3 && activations==1 && removals==1,"callback dispatch");
    std::cout<<"monster chapter script preemption and owner callbacks passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
