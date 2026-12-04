#include "core/combat/scripts.h"
#include "core/characters/monster_combat_handoff.h"
#include "core/scripting/native_script_combat_config.h"
#include "core/scripting/script_combat_start.h"
#include "core/scripting/script_combat_vip_monster.h"
#include <bit>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {
struct ChapterCombatScripts::Impl final:IScriptCombatStartRuntime {
    std::ostream& trace;
    NativeScriptCombatConfig configuration;
    ScriptCombatExecutor executor;
    IMonsterCombatHandoffServices* handoff{};
    IMonsterCombatHandoffServices* active{};
    unsigned invocations{};
    explicit Impl(std::ostream& output):trace(output){executor.address=1;}
    void RequireIdle()const{if(invocations)throw std::logic_error("reentrant Combat script owner mutation");}
    IMonsterCombatHandoffServices& Document(){
        if(!active)throw std::logic_error("Combat script request has no active document");
        return *active;
    }
    ScriptCombatExecutor& ScriptExecutor()override{return executor;}
    void CreateDocument(std::string_view root)override{
        if(active)throw std::logic_error("overlapping Combat script request");
        if(!handoff)throw std::logic_error("registered Combat state handoff is not bound");
        handoff->CreateDocument(root);active=handoff;
    }
    void SetCombatWorld(std::string_view node,std::string_view world,std::uint32_t mode,std::uint32_t count)override{
        Document().SetCombatWorld(node,world,mode,std::bit_cast<std::int32_t>(count));
    }
    void SetCombatMonster(std::uint32_t id,std::uint32_t value,std::uint32_t group)override{
        Document().SetCombatMonster(id,value,group);
    }
    void LogStartCombat(std::uint32_t line,std::string_view placeholder,std::uint32_t count,std::string_view world)override{
        if(line!=0x339u||placeholder!="none"||!active)throw std::logic_error("invalid Combat script log boundary");
        trace<<"Combat script request: world="<<world<<" monsters="<<count<<'\n';
    }
    std::uint32_t GameInstance()override{return 1;}
    void EnterGameState(std::uint32_t game,std::uint32_t state)override{
        if(game!=1||state!=3)throw std::logic_error("invalid Combat script state identity");
        Document().EnterState(state);
    }
    std::uint32_t DestroyDocument()noexcept override{
        if(!active)return 0;
        auto* document=active;active=nullptr;
        return std::bit_cast<std::uint32_t>(document->DestroyDocument());
    }
};
ChapterCombatScripts::ChapterCombatScripts(std::ostream& trace):impl_(std::make_unique<Impl>(trace)){}
ChapterCombatScripts::~ChapterCombatScripts()=default;
ScriptResponse ChapterCombatScripts::Invoke(const ScriptRequest& request){
    auto& s=*impl_;
    // Entry callbacks may update configuration or the pending queue, just as
    // the PC's distinct configuration/executor owners permit. Only replacing
    // borrowed owners and overlapping temporary documents are forbidden.
    ++s.invocations;struct Guard{Impl& s;~Guard(){--s.invocations;}}guard{s};
    const auto id=request.call.system_id;const auto& a=request.call.arguments;
    const auto count=[&](std::size_t expected){if(a.size()!=expected)throw std::invalid_argument("invalid Combat script argument count");};
    const auto word=[&](std::size_t i){return std::bit_cast<std::uint32_t>(std::get<std::int32_t>(a.at(i)));};
    switch(id){
    case 92:{
        count(2);const auto monster=word(0),position=word(1);
        (void)s.executor.commands.Push(monster,position);break;
    }
    case 93:{
        count(4);const auto enabled=std::get<bool>(a[0]);const auto slot=word(1),value=word(2),type=word(3);
        (void)ScriptCombatConfig::Configure(enabled?1u:0u,slot,value,type,s.configuration);break;
    }
    case 94:case 95:case 218:
        count(1);s.configuration.SetText(id==94?CombatConfigTextSlot::bgm:id==95?CombatConfigTextSlot::camera:CombatConfigTextSlot::ground_camera,std::get<std::string>(a[0]));break;
    case 230:count(1);(void)ScriptCombatVipMonster::Configure(word(0),s.configuration);break;
    case 96:{
        count(1);const auto& world=std::get<std::string>(a[0]);
        (void)ScriptCombatStarter::Start(world.c_str(),s);break;
    }
    default:throw std::invalid_argument("unknown Combat script service");
    }
    return {};
}
void ChapterCombatScripts::BindHandoff(IMonsterCombatHandoffServices& handoff){
    auto& s=*impl_;s.RequireIdle();if(s.handoff)throw std::logic_error("Combat script handoff already bound");s.handoff=&handoff;
}
void ChapterCombatScripts::UnbindHandoff(){impl_->RequireIdle();impl_->handoff=nullptr;}
bool ChapterCombatScripts::HandoffBound()const noexcept{return impl_->handoff!=nullptr;}
ICombatConfigurationState& ChapterCombatScripts::Configuration()noexcept{return impl_->configuration;}
std::span<const ScriptCommandRecord> ChapterCombatScripts::PendingMonsters()const noexcept{return impl_->executor.commands.Commands();}
}
