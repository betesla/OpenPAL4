#pragma once
#include "core/characters/monster_proximity_checker.h"
#include "core/characters/monster_pursuit_collision_speed.h"
#include "core/characters/controller.h"
#include "core/characters/player.h"

namespace pal4::portable {
// Borrowed identities must refer to the same live PlayerRoster and remain
// stable while a monster retains a target. Zero means not registered.
class MonsterPlayerView final {
public:
    using IdentityResolver=std::function<std::uint32_t(std::uint32_t)>;
    // Uses the Scene PlayerRoster's existing logical identity domain.
    MonsterPlayerView(const PlayerRoster&,const ActorController&);
    MonsterPlayerView(const PlayerRoster&,const ActorController&,IdentityResolver);
    MonsterProximityActor ControlledActor() const;
    [[nodiscard]] bool EncounterProtected() const noexcept;
    MonsterPursuitTarget Target(std::uint32_t token) const;
    // 433EA0 consumes a previously retained Player object even if hidden.
    std::array<float,3> InteractionPosition(std::uint32_t token) const;
    std::array<float,3> InteractionForward(std::uint32_t token) const;
    std::array<float,3> TargetForward(std::uint32_t token) const;
    std::uint32_t Identity(std::uint32_t index) const;
    std::array<std::uint32_t,4> RegisteredIdentities() const;
    bool UsesExternalIdentities() const noexcept {return external_identities_;}
    // Compatibility spelling for the Scene PlayerRoster identity value.
    static std::uint32_t Token(std::uint32_t index);
private:
    std::uint32_t PlayerIndex(std::uint32_t token) const;
    const PlayerRoster& players_;
    const ActorController& controller_;
    IdentityResolver identity_;
    bool external_identities_{};
};
}
