#include "core/combat/scripts.h"
#include "core/combat/handoff.h"
#include "core/combat/runtime.h"
#include "core/combat/request_config.h"
#include "core/session/game_services.h"
#include "core/session/game_session.h"
#include "core/scripting/script_combat_config.h"
#include "core/scripting/script_command_queue.h"
#include <tinyxml.h>
#include <array>
#include <iostream>
#include <filesystem>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void Reject(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}Check(caught,"missing rejection");}
struct ScriptBridge final:IScriptServices {
    GameServices& services;std::uint64_t sequence{};
    explicit ScriptBridge(GameServices& value):services(value){}
    ScriptResponse Invoke(const ScriptCall& call)override{return services.Invoke({{2,++sequence},call});}
};
}
int main(int argc,char** argv)try{
    Check(argc==1||argc==3,"expected no arguments or original-gamedata fresh-output");
    std::ostringstream trace;ChapterCombatScripts owner(trace);GameServices services(trace);
    services.combat_script=[&](const ScriptRequest& request){return owner.Invoke(request);};
    std::uint64_t sequence{};
    const auto call=[&](int id,std::vector<ScriptValue> args){
        const ScriptCall value{id,10300,std::move(args)};
        const auto result=services.Invoke({{1,++sequence},value});
        Check(!result.suspend&&std::holds_alternative<std::monostate>(result.value),"void Combat callback invented a wait/result");
    };
    auto state=owner.Configuration().Snapshot();
    Check(state.words==std::array<std::uint32_t,5>{0,0,0,0,1}&&state.flags==std::array<std::uint8_t,3>{1,0,0},"original constructor configuration");
    call(96,{std::string("M01")}); // No allocation/commands: original does nothing.
    // Same requests as original M01's first scripted combat.
    call(92,{std::int32_t(2579),std::int32_t(1)});
    call(92,{std::int32_t(2580),std::int32_t(0)});
    call(92,{std::int32_t(2580),std::int32_t(2)});
    call(94,{std::string("P39")});call(95,{std::string("CA7")});call(218,{std::string("CA12")});
    call(93,{true,std::int32_t(4),std::int32_t(2579),std::int32_t(2)});
    state=owner.Configuration().Snapshot();
    Check(state.words==std::array<std::uint32_t,5>{4,2579,0,0,2}&&state.flags==std::array<std::uint8_t,3>{1,1,1},"shared original configuration result");
    Check(state.texts[0].value=="P39"&&state.texts[1].value=="CA7"&&state.texts[2].value=="CA12","independent Combat text slots");
    call(230,{std::int32_t(2597)});
    const auto vip=owner.Configuration().Snapshot();
    Check(vip.words[3]==2597&&vip.words[4]==2&&vip.flags==state.flags,"VIP overwrote configuration flags/type");
    call(93,{false,std::int32_t(-1),std::int32_t(-2),std::int32_t(3)});
    Check(owner.Configuration().Snapshot().words[4]==2,"unsupported config type did not preserve original value");
    Reject([&]{call(96,{std::string("M01")});});
    Check(owner.PendingMonsters().size()==3,"unbound state consumed pending records");
    unsigned dispatches{},property{};bool fail=true;
    ChapterCombatRuntime* live{};
    ChapterCombatRuntime runtime([]{return std::optional<std::int32_t>(1);},
        [](std::string_view){return std::string("unused-for-script-world");},
        [&](auto value){property=value;auto config=owner.Configuration().Snapshot();config.words[2]=value;owner.Configuration().ApplyConfiguration(config);},[&](auto stateId,auto request){
            Check(stateId==3&&owner.PendingMonsters().size()==3,"queue cleared before synchronous state Entry");
            Reject([&]{owner.UnbindHandoff();});
            if(fail)throw std::runtime_error("controlled Entry failure");
            call(95,{std::string("CA9")});
            Check(owner.Configuration().Snapshot().texts[1].value=="CA9","Entry callback cannot update the actual shared configuration");
            Reject([&]{call(96,{std::string("M01")});});
            call(92,{std::int32_t(999),std::int32_t(4)});
            Check(owner.PendingMonsters().size()==4,"Entry callback could not append to the actual executor");
            live->AssignRequest(request);++dispatches;
        });live=&runtime;
    ChapterCombatHandoff handoff(runtime);owner.BindHandoff(handoff);
    Reject([&]{owner.BindHandoff(handoff);});
    Reject([&]{call(96,{std::string("M01")});});
    Check(!handoff.DocumentOpen()&&owner.PendingMonsters().size()==3&&!runtime.AssignedRequest(),"failed Entry did not clean temporary request/preserve queue");
    fail=false;call(96,{std::string("M01")});
    Check(dispatches==1&&property==1&&owner.PendingMonsters().empty()&&!handoff.DocumentOpen(),"successful shared Start publication/queue cleanup");
    ChapterCombatRequestConfig request(runtime);const auto config=runtime.AssignedRequest();
    Check(request.FindAttributeString(config,"CombatScene")=="CombatWorld"&&request.FindAttributeString(config,"CombatArea")=="M01"&&request.ChildCount(config)==3,"original request root properties");
    std::vector<std::array<std::int32_t,3>> monsters;
    request.CreateMonsters(config,3,[&](auto id,auto position,auto abnormal){monsters.push_back({id,static_cast<std::int32_t>(position),abnormal});});
    Check(monsters==std::vector<std::array<std::int32_t,3>>{{2579,1,0},{2580,0,0},{2580,2,0}},"pending source order or per-monster values changed");
    runtime.ClearAssignedRequest();owner.UnbindHandoff();
    if(argc==3){
        Check(std::filesystem::create_directory(argv[2]),"fresh host evidence directory required");
        ChapterHost host;host.directory=argv[2];host.game_data=argv[1];
        host.trace.open(std::filesystem::path(argv[2])/"runtime.log");
        InitializeChapterHost(host);BeginNewGame(host);
        Check(host.combat_scripts&&host.game_services&&host.game,"actual NewGame did not create Combat script route");
        auto* persistent=host.combat_scripts.get();
        const ScriptCall bgm{94,10300,{std::string("P39")}};
        (void)host.game_services->Invoke({{4,1},bgm});
        Check(persistent->Configuration().Snapshot().texts[0].value=="P39","actual ChapterHost does not consume its shared configuration");
        StopGame(host);BeginNewGame(host);
        Check(host.combat_scripts.get()==persistent&&persistent->Configuration().Snapshot().texts[0].value=="P39","host startup replaced process-owned Combat configuration");
        StopGame(host);
        std::cout<<"actual original-CPK NewGame composition and persistent Combat script owner passed\n";
    }
    call(96,{std::string("M01")}); // Capacity remains allocated; empty size still does nothing.
    Check(dispatches==1&&!owner.HandoffBound(),"empty retained-capacity queue dispatched");
    Reject([&]{call(92,{std::int32_t(1)});});
    Reject([&]{call(92,{std::int32_t(1),std::string("bad")});});
    Check(owner.PendingMonsters().empty(),"malformed request partially appended");
    owner.BindHandoff(handoff);
    ScriptGlobals globals{};ScriptBridge bridge(services);ScriptSession vm(globals,bridge);
    // Diagnostic source only, matching the actual M01 first-battle requests.
    // Production continues to read original CSB; no generated script is shipped.
    vm.Compile("CombatRouting",R"(void Request() {
        giAddCombatMonster(2579,1);giAddCombatMonster(2580,0);giAddCombatMonster(2580,2);
        giConfigCombatBgm("P39");giConfigCombatCamera("CA7");giConfigCombatGroundCamera("CA12");
        giConfigCombatParam(true,4,2579,2);giStartCombat("M01");
    })");
    vm.Start("CombatRouting","void Request()");
    Check(vm.Execute()==ScriptState::finished,"actual VM/catalog to GameServices Combat routing");
    Check(dispatches==2&&request.ChildCount(runtime.AssignedRequest())==3&&owner.PendingMonsters().empty(),"VM request publication or queue clearing");
    Check(owner.Configuration().Snapshot().words[2]==1,"request property110 did not use the same actual configuration owner");
    runtime.ClearAssignedRequest();owner.UnbindHandoff();
    std::cout<<"production GameServices Combat routing, reused PC configuration/Start, original M01 request, synchronous Entry failure/retry and queue ownership passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
