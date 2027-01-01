#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_event_dispatcher.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/physical_provider.h"
#include "physical_settlement_cases.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/base/random_number_generator.h"
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>
#include <array>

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

#ifdef PAL4_MOD_COMBAT
struct PhysicalProbe final : IPhysicalDamageProvider {
    IPhysicalDamageProvider* delegate{};
    unsigned begins{}, ends{}, failures{}, calls{};
    bool open{}, fail_begin{}, fail_evaluate{};
    CombatDamagePair result{};
    void Begin() override {
        Check(!open);
        if(fail_begin)throw std::logic_error("test Begin failure");
        if(delegate)delegate->Begin();
        open=true;
        ++begins;
    }
    CombatDamagePair Evaluate(const PhysicalInput& input) override {
        if(fail_evaluate)throw std::logic_error("test Evaluate failure");
        if(open)++calls;
        if(delegate)result=delegate->Evaluate(input);
        return result;
    }
    void End(bool success) noexcept override {
        if(delegate)delegate->End(success);
        open=false;
        ++ends;
        if(!success)++failures;
    }
};
#endif
}
// Called on a dedicated original-data fixture with distinct live actor IDs.
void TestCombatNormalAttackEffects(CombatActorRegistry& registry,ChapterCombatSystemOwner& system,
    CombatSkillExecution& skills,const CombatFormulaCatalog& formulas,CombatSkillSystemOwner& skill_system,
    IPhysicalDamageProvider* physical,
    RandomNumberGenerator& rng,std::uint32_t source,std::uint32_t target){

    if(source==target)throw std::invalid_argument("distinct attack participants required");
    physical_cases::run();
#ifdef PAL4_MOD_COMBAT
    Check(physical!=nullptr);
    PhysicalProbe probe;
    probe.delegate=physical;
    physical=&probe;
#endif
    CombatNormalAttackProbability probability(registry,formulas,skill_system,physical);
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
#ifdef PAL4_MOD_COMBAT
    // A dropped inner target invalidates the entire action, even if its
    // exception is caught by a caller before the outer scope retires.
    {
        PhysicalProbe failed;
        CombatNormalAttackProbability isolated(registry,formulas,skill_system,&failed);
        CombatNormalAttackEffects guarded(registry,system,skills,isolated,events,actor_services,reactions);
        failed.fail_begin=true;
        try {
            (void)guarded.Handle(task,base+target*stride);
            Check(false);
        } catch(const std::logic_error& error){Check(std::string_view(error.what())=="test Begin failure");}
        Check(!failed.open && !failed.begins && !failed.ends);
        failed.fail_begin=false;
        failed.fail_evaluate=true;
        {
            ICombatNormalAttackEffects::Impact outer(guarded);
            try {
                (void)guarded.Handle(task,base+target*stride);
                Check(false);
            } catch(const std::logic_error& error){Check(std::string_view(error.what())=="test Evaluate failure");}
            Check(failed.open && failed.begins==1 && !failed.ends);
        }
        Check(!failed.open && failed.ends==1 && failed.failures==1 && events.names.empty() &&
              !reactions.wounded && read(target)==saved_hp);
        rng.Seed(hit_seed);
    }
    const auto repeat=std::getenv("PAL4_MOD_S2_REPEAT");
    if(repeat && std::string_view(repeat)=="1"){
        constexpr std::array expected_hp{184,178,170};
        Check(saved_hp==210 && hit_seed==1u && probe.calls==0u);
        const auto attacker_hp=read(source);
        const auto prior=probe.begins;
        RandomNumberGenerator::Snapshot first_draws;
        for(std::size_t i=0;i<expected_hp.size();++i){
            set(target,saved_hp);
            rng.Seed(hit_seed);
            (void)effects.Handle(task,base+target*stride);
            const auto after=read(target);
            std::fprintf(stderr,
                "s2-combat hit=%zu source=%u target=%u mode=1 seed=%u samples=%u main=%.9g secondary=%.9g "
                "hp_before=%d hp_after=%d reflected=%d events=%zu wounded=%u evaluations=%u\n",
                i+1,source,target,hit_seed,rng.Index(),probe.result.main,probe.result.secondary,
                saved_hp,after,attacker_hp-read(source),events.names.size(),reactions.wounded,probe.calls);
            if(!i)first_draws=rng.Capture();
            Check(rng.Index()==9u && rng.Capture()==first_draws && after==expected_hp[i]);
            Check(probe.calls==i+1 && probe.begins==prior+i+1 && probe.ends==probe.begins &&
                  !probe.failures && !probe.open && read(source)==attacker_hp);
            Check(events.names.size()==i+1 && events.names.back()=="ae_physical_attack" &&
                  reactions.wounded==i+1 && !reactions.miss && reactions.fend==1);
        }
        return;
    }
#endif
    // S0.1: bracket the production damage trace; never re-evaluate a formula to
    // guess what Handle returned. Seed search is outside both measurements.
    const auto handle_hit=[&](const char* name){
        const auto enabled=std::getenv("PAL4_MOD_S0_COMBAT");
        if(!enabled || std::string_view(enabled)!="1"){
            (void)effects.Handle(task,base+target*stride);
            return;
        }
        const auto previous=std::clog.precision(std::numeric_limits<float>::max_digits10);
        struct Precision {std::streamsize old;~Precision(){std::clog.precision(old);}} precision{previous};
        auto shadow=rng;
        const auto source_hp=read(source),target_hp=read(target);
        const auto prior=reactions;
        const auto first=events.names.size();
        std::clog<<"s0-combat begin case="<<name<<" seed="<<hit_seed
                 <<" attacker_hp_before="<<source_hp<<" target_hp_before="<<target_hp<<'\n';
        (void)effects.Handle(task,base+target*stride);
        // Seed leaves the index at 624. Verify the entire post-state against
        // a private copy, rejecting wraps rather than counting modulo 624.
        const auto samples=rng.Index();
        Check(samples>0u && samples<=RandomNumberGenerator::kStateCount);
        for(std::uint32_t i=0;i<samples;++i)(void)shadow.Next();
        Check(shadow.Capture()==rng.Capture());
        Check(events.names.size()==first+1u && events.names.back()=="ae_physical_attack");
        std::clog<<"s0-combat end samples="<<samples<<" attacker_hp_after="<<read(source)
                 <<" target_hp_after="<<read(target)<<" reflected_hp_loss="<<source_hp-read(source)
                 <<" reflection_blocked="<<actor_services.BlocksReflectedDamage(source)
                 <<" ae_physical_attack="<<events.names.size()-first
                 <<" wounded="<<reactions.wounded-prior.wounded<<" miss="<<reactions.miss-prior.miss
                 <<" fend="<<reactions.fend-prior.fend<<std::endl;
    };
    handle_hit("hit");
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
        handle_hit("c2_blocked");
        stage="C2 blocked HP check";Check(read(target)==saved_hp);
        stage="C2 one-shot consumed";
        Check(property.SetCurrentStat(7u,saved_hp-1)==saved_hp-1 && read(target)==saved_hp-1);
        stage="C2 clear";Check(property.SetSecondaryStatus(0u,clear,{})==0u && cleanup==1u);
    } catch (const std::exception& error) {
        std::fprintf(stderr,"normal attack failed at %s: %s\n",stage,error.what());std::fflush(stderr);throw;
    }

}
}
