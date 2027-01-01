#include "core/combat/combat_normal_attack_processor.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "media/audio/sound.h"
#include "core/combat/combat_script_task_operations.h"
#include <bit>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable {
struct CombatNormalAttackProcessor::Impl final:INormalAttackProcessRuntime {
    static constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    struct Cursor {std::vector<std::uint32_t> actors;std::vector<CombatActorRegistry::Lease> leases;std::size_t position{};};
    CombatActorRegistry& registry;CombatStageEntry& stage;ChapterCombatSystemOwner& system;
    const CombatFormulaCatalog& formulas;SoundServices& sound;ICombatNormalAttackEffects& effects;
    std::map<std::uint32_t,Cursor> cursors;std::uint32_t next{1};bool busy{};
    Impl(CombatActorRegistry& a,CombatStageEntry& t,ChapterCombatSystemOwner& s,const CombatFormulaCatalog& f,SoundServices& v,ICombatNormalAttackEffects& e)
        :registry(a),stage(t),system(s),formulas(f),sound(v),effects(e){}
    std::uint32_t Id(std::uint32_t address)const {
        if(address<=base || (address-base)%stride)throw std::invalid_argument("Combat normal attack actor address");
        const auto id=(address-base)/stride;if(!registry.Contains(id))throw std::out_of_range("retired Combat normal attack actor");return id;
    }
    std::uint32_t Address(std::uint32_t id)const {if(!id || id>(0xfffff000u-base)/stride || !registry.Contains(id))throw std::out_of_range("Combat normal attack actor identity");return base+id*stride;}
    std::uint32_t ReadWord(std::uint32_t a)override{return system.Memory().ReadDword(a);}
    void WriteScale(std::uint32_t a,float v)override{system.Memory().WriteDword(a,std::bit_cast<std::uint32_t>(v));}
    void PlayAttackSound(std::uint32_t actor,std::uint32_t selector)override{
        if(selector!=1u)throw std::invalid_argument("Combat normal attack sound selector");
        const auto id=Id(actor);std::string name;
        if(registry.Kind(id)==CombatActorKind::player)name=registry.Player(id).RoleData().sounds[2];
        else {const auto* field=registry.Monster(id).BaseProperties().Find("SOUND_WOUNDED3");if(!field || !std::holds_alternative<std::string>(*field))throw std::logic_error("Combat attack sound field absent");name=std::get<std::string>(*field);}
        if(name.empty() || system.ReadByte(system.Token()+516u))return;
        (void)sound.PlayEffectSample("gamedata\\PALSound\\"+name,true);
    }
    std::uint32_t ActorMode(std::uint32_t actor)override{
        const auto id=Id(actor);if(registry.Kind(id)==CombatActorKind::player)return registry.Player(id).RoleData().words[6];
        const auto* field=registry.Monster(id).BaseProperties().Find("PHYSICAL_ATK_TARGETT");
        if(!field || !std::holds_alternative<std::uint32_t>(*field))throw std::logic_error("Combat attack target mode absent");
        return std::get<std::uint32_t>(*field);
    }
    float DamageScale(std::uint32_t i)override{return formulas.FloatAt(static_cast<std::int32_t>(i));}
    std::uint32_t TargetIterator(std::uint32_t actor)override{
        const auto id=Id(actor);if(!next)throw std::overflow_error("Combat attack cursor exhaustion");Cursor c;
        c.actors=registry.Kind(id)==CombatActorKind::player?stage.PlayerStage():stage.Stage();
        for(auto value:c.actors)c.leases.push_back(registry.Retain(value));
        const auto token=next++;cursors.emplace(token,std::move(c));return token;
    }
    bool IteratorAtEnd(std::uint32_t c)override{const auto& x=cursors.at(c);return x.position>=x.actors.size();}
    std::uint32_t IteratorCurrent(std::uint32_t c)override{const auto& x=cursors.at(c);return Address(x.actors.at(x.position));}
    void IteratorNext(std::uint32_t c)override{auto& x=cursors.at(c);if(x.position>=x.actors.size())throw std::out_of_range("Combat attack cursor end");++x.position;}
    void ReleaseIterator(std::uint32_t c)override{if(!cursors.erase(c))throw std::out_of_range("Combat attack cursor");}
    bool ActorEligible(std::uint32_t actor)override{const auto id=Id(actor);return registry.Kind(id)==CombatActorKind::player?registry.Player(id).ActorState().current[77]!=3:registry.Monster(id).HealthState()!=3;}
    void HandleActor(std::uint32_t task,std::uint32_t actor)override{(void)Id(actor);(void)effects.Handle(task,actor);}
};
CombatNormalAttackProcessor::CombatNormalAttackProcessor(CombatActorRegistry& a,CombatStageEntry& t,ChapterCombatSystemOwner& s,const CombatFormulaCatalog& f,SoundServices& v,ICombatNormalAttackEffects& e):impl_(std::make_unique<Impl>(a,t,s,f,v,e)){}
CombatNormalAttackProcessor::~CombatNormalAttackProcessor()=default;
std::uint8_t CombatNormalAttackProcessor::Process(std::uint32_t task){
    auto& p=*impl_;if(p.busy || !task)throw std::logic_error("Combat normal attack reentered");
    const auto source=p.ReadWord(task+60u),destination=p.ReadWord(task+64u);
    CombatActorRegistry::Lease actor_lease,target_lease;
    if(source && destination){actor_lease=p.registry.Retain(p.Id(source));target_lease=p.registry.Retain(p.Id(destination));}
    p.busy=true;struct Guard{bool& busy;~Guard(){busy=false;}} guard{p.busy};
#ifdef PAL4_MOD_COMBAT
    ICombatNormalAttackEffects::Impact impact(p.effects);
#endif
    return NormalAttackTask::Process(task,p);
}
}
