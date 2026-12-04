#pragma once

#include "core/characters/actor_playback.h"
#include "core/combat/combat_actor_registry.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace pal4::portable {
class CombatActorActionEvents;
class CombatSkillExecution;
class ICombatActorEventDispatcher;

// Owns the original FendOff reaction. Models stay owned by the combat roster;
// this owner leases participants and borrows playback.
class CombatReactionOwner final {
public:
    using PlaybackResolver = std::function<ActorPlayback&(std::uint32_t)>;
    using PrepareMotion = std::function<void(std::uint32_t,std::uint32_t)>;

    CombatReactionOwner(CombatActorRegistry&, CombatSkillExecution&,
                        CombatActorActionEvents&, ICombatActorEventDispatcher&,
                        PlaybackResolver, PrepareMotion = {});
    ~CombatReactionOwner();
    CombatReactionOwner(const CombatReactionOwner&) = delete;
    CombatReactionOwner& operator=(const CombatReactionOwner&) = delete;

    // actor is task +60; target at +64 owns the original z05 motion child.
    void BeginFendOff(std::uint32_t actor, std::uint32_t target);
    // Called at the impact child's BeginRun boundary; the caller owns GOM scheduling.
    void ProcessFendOffImpact(std::uint32_t actor);
    // GOM impact child has its own source/target words and executes before
    // the separately scheduled message animation child.
    void ProcessFendOffImpact(std::uint32_t actor, std::uint32_t target);
    void EndFendOff(std::uint32_t actor);
    // Consumes the original 64-byte preparation child for its target actor.
    void PrepareAction(std::uint32_t actor);
    void FendOffed(std::uint32_t actor, std::uint32_t target);
    void Close();
    [[nodiscard]] std::size_t ActiveCount() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
