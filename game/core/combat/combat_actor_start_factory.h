#pragma once

#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_player_state_events.h"
#include <cstdint>
#include <memory>

namespace pal4 {
class IActorManagerEffectSetupRuntime;
class RandomNumberGenerator;
}
namespace pal4::portable {
class CombatSkillSystemOwner;
class CombatSkillExecution;
class CombatMonsterStateEvents;class PlayerRoster;
class CombatActorStartMotion;
class CombatActorEffectOwner;

// The live host supplies the missing effect attachment. Addresses are logical actor images valid
// for the synchronous call; the returned runtimes must resolve those images.
class ICombatActorStartHost {
public:
    virtual ~ICombatActorStartHost() = default;
    virtual void ValidateReady() = 0;
    virtual IActorManagerEffectSetupRuntime& Effects(std::uint32_t actor,std::uint32_t image) = 0;
    // Null means this host has not supplied the skill-effect binding.
    virtual CombatActorEffectOwner* SkillEffects() noexcept {return nullptr;}
};

// A single session owns its skill execution and monster stat/alive receivers.
// The skill system, random source and host must outlive this factory and session.
class CombatActorStartFactory final : public ICombatActorStartServicesFactory, public ICombatPlayerStateServices {
public:
    CombatActorStartFactory(CombatSkillSystemOwner&, pal4::RandomNumberGenerator&,
                            const PlayerRoster&, ICombatActorStartHost&);
    ~CombatActorStartFactory() override;
    std::unique_ptr<ICombatActorStartServices> Create(CombatActorRegistry&,
        pal4::NativeScriptEventRouter&, CombatSystemManagerEvents&,
        ICombatSchedulingContext&) override;
    void PrepareRetirement() override;
    std::size_t RetainedActorLeases(std::uint32_t actor) const override;
    void RetireMonster(CombatMonsterModel&, std::uint32_t actor) override;
    void RetirePlayer(CombatPlayerModel&, std::uint32_t actor) override;
    CombatSkillExecution& Skills();
    CombatMonsterStateEvents& MonsterEvents();
    CombatActorStartMotion& Motion();
    // A substituted Player keeps skills and roster identity, but its staged
    // motion binding must be retired before that Player can enter again.
    void RetirePlayerStageMotion(std::uint32_t actor);
    // Executes the same Player alive transition used during stage entry.
    void BecomePlayerAlive(std::uint32_t actor);
    void MirrorLevel(CombatPlayerModel&,std::uint32_t actor,std::int32_t value) override;
    void BecomeAlive(CombatPlayerModel&,std::uint32_t actor) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
