#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_event_dispatcher.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/base/random_number_generator.h"
#include <stdexcept>
#include <cstdio>
#include <string>
#include <vector>

namespace pal4::portable {
namespace {
struct ActorServices final:ICombatNormalAttackActorServices {
    bool ReadyForAction(std::uint32_t) override{return true;}
    std::uint32_t PrimaryMotionState(std::uint32_t) override{return 0;}
    std::uint32_t SetPrimaryMotionState(std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected mode change");}
    std::uint32_t CombatMode(std::uint32_t) override{return 0;}
    bool BlocksReflectedDamage(std::uint32_t) override{return true;}
    std::int32_t AttackMetric(std::uint32_t,std::uint32_t,std::uint32_t) override{return 0;}
};
struct Events final:ICombatActorEventDispatcher {
    std::vector<std::string> names;
    std::uint32_t DispatchActorEvent(std::string_view name,std::uint32_t,std::optional<std::uint32_t>) override{names.emplace_back(name);return 0;}
};
struct Reactions final:ICombatReactionTasks {
    unsigned wounded{},miss{},fend{};
    std::uint8_t RegisterWounded(std::uint32_t,std::uint32_t) override{++wounded;return 1;}
    std::uint8_t RegisterMiss(std::uint32_t,std::uint32_t) override{++miss;return 1;}
    std::uint8_t RegisterFendOff(std::uint32_t,std::uint32_t) override{++fend;return 1;}
};
void Check(bool value){if(!value)throw std::runtime_error("normal attack effects contract failed");}
}
// Called on a dedicated original-data fixture with distinct live actor IDs.
void TestCombatNormalAttackEffects(CombatActorRegistry& registry,ChapterCombatSystemOwner& system,
    CombatSkillExecution& skills,CombatNormalAttackProbability& probability,
    RandomNumberGenerator& rng,std::uint32_t source,std::uint32_t target){

    if(source==target)throw std::invalid_argument("distinct attack participants required");
    const auto read=[&](std::uint32_t id){return registry.Kind(id)==CombatActorKind::player?
        registry.Player(id).CurrentStat(7u):registry.Monster(id).CurrentStat(7u);};
    const auto set=[&](std::uint32_t id,std::int32_t value){if(registry.Kind(id)==CombatActorKind::player)
        (void)registry.Player(id).SetCurrentStat(7u,value);else (void)registry.Monster(id).SetCurrentStat(7u,value);};
    const auto saved_rng=rng;const auto saved_hp=read(target);
    struct Restore {RandomNumberGenerator& rng;RandomNumberGenerator saved;decltype(set)& restore_health;std::uint32_t target;std::int32_t hp;
        ~Restore(){rng=saved;restore_health(target,hp);}} restore{rng,saved_rng,set,target,saved_hp};
    if(saved_hp<2)throw std::invalid_argument("normal attack fixture requires target health");
    ActorServices actor_services;Events events;Reactions reactions;
    CombatNormalAttackEffects effects(registry,system,skills,probability,events,actor_services,reactions);
    const auto task=system.Memory().Allocate(76u);
    struct Free {ObjectMemory& memory;std::uint32_t task;~Free(){(void)memory.Free(task);}} free{system.Memory(),task};
    constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    system.Memory().WriteDword(task+60u,base+source*stride);system.Memory().WriteDword(task+64u,base+target*stride);
    system.Memory().WriteByte(task+72u,1u);
    Check(effects.Handle(task,base+target*stride)==1u && read(target)==saved_hp-1 && reactions.fend==1u);
    set(target,saved_hp);system.Memory().WriteByte(task+72u,0u);system.Memory().WriteByte(task+73u,1u);
    bool found=false;std::uint32_t hit_seed{};
    for(std::uint32_t seed=1;seed<10000 && !found;++seed){
        rng.Seed(seed);
        if(probability.CheckHit(source,target) || probability.CheckFloatProperty(source,target))continue;
        (void)probability.CheckDodge(source,target,0.0f);
        const auto damage=probability.Calculate(source,target,true);
        if(damage.main<=-1.0f){rng.Seed(seed);hit_seed=seed;found=true;}
    }
    Check(found);
    (void)effects.Handle(task,base+target*stride);
    Check(read(target)<saved_hp && reactions.wounded==1u && events.names==std::vector<std::string>{"ae_physical_attack"});

    // Real normal attack calls target slot36 and then AddValue7; the C2
    // wrapper must consume that HP write, not just synthetic setter probes.
    set(target,saved_hp);
    auto& property=skills.Property(target);
    unsigned cleanup{};
    const auto clear=[&](std::uint32_t group){if(group!=41u)throw std::logic_error("C2 cleanup group");++cleanup;};
    const char* stage="C2 install";
    try {
        Check(property.SetSecondaryStatus(2u,clear,{})==2u);
        stage="C2 real normal hit";rng.Seed(hit_seed);
        (void)effects.Handle(task,base+target*stride);
        stage="C2 blocked HP check";Check(read(target)==saved_hp);
        stage="C2 one-shot consumed";
        Check(property.SetCurrentStat(7u,saved_hp-1)==saved_hp-1 && read(target)==saved_hp-1);
        stage="C2 clear";Check(property.SetSecondaryStatus(0u,clear,{})==0u && cleanup==1u);
    } catch (const std::exception& error) {
        std::fprintf(stderr,"normal attack failed at %s: %s\n",stage,error.what());std::fflush(stderr);throw;
    }

}
}
