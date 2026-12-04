#pragma once

#include "core/characters/actor_playback.h"
#include "core/combat/combat_actor_registry.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace pal4::portable {
class CombatSkillExecution;

struct CombatStuntImpactRecord {
    std::uint32_t id{};
    std::uint32_t attached_skill{};
    std::uint32_t target_kind{};
    std::uint32_t stunt_flags{};
};

// Stage order and actor eligibility are supplied by the live Combat owners.
// The consumer never infers a target list from registry allocation order.
struct CombatStuntImpactServices {
    std::function<std::vector<std::uint32_t>(std::uint32_t)> stage_order;
    std::function<bool(std::uint32_t, std::uint32_t)> actor_property;
    std::function<bool(std::uint32_t)> actor_ready;
    std::function<void(std::uint32_t, std::uint32_t, std::uint32_t)> apply_hit;
    std::function<void(std::uint32_t, std::uint32_t)> set_state12;
    std::function<void(std::uint32_t)> set_state_one;
    std::function<float()> group_damage_scale;
};

// First portable consumer boundary for a Stunt action. ActorPlayback owns AMF
// timing; shared StuntTask owns target dispatch; CombatSkillExecution owns the
// attached Skill callback chain. GOM effect creation/completion remains a
// separate provider and must be connected before this owner is production-bound.
class CombatStuntImpactConsumer final {
public:
    using PlaybackResolver = std::function<ActorPlayback&(std::uint32_t)>;

    CombatStuntImpactConsumer(CombatActorRegistry&, CombatSkillExecution&,
                              PlaybackResolver, CombatStuntImpactServices);
    ~CombatStuntImpactConsumer();
    CombatStuntImpactConsumer(const CombatStuntImpactConsumer&) = delete;
    CombatStuntImpactConsumer& operator=(const CombatStuntImpactConsumer&) = delete;

    void Begin(CombatStuntImpactRecord, std::uint32_t source,
               std::uint32_t target, std::string animation);
    // Retire after ActorPlayback::Advance returns; callbacks cannot unbind
    // themselves while the playback dispatcher is active.
    void Retire(std::uint32_t source);
    void Cancel(std::uint32_t source);
    [[nodiscard]] bool Active(std::uint32_t source) const noexcept;
    [[nodiscard]] bool PlaybackFinished(std::uint32_t source) const;
    [[nodiscard]] std::size_t ImpactCount(std::uint32_t source) const;
    void Close();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
