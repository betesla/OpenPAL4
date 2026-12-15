#include "core/combat/combat_scene_update_owner.h"

#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kOutcomeToken = 1u;
}

CombatSceneUpdateOwner::CombatSceneUpdateOwner(std::uint32_t owner,
    std::uint32_t quick_end_seed, CombatSystemFrameState& state,
    ICombatSystemFrameUpdateServices& frame, ICombatSceneUpdateHost& host)
    : owner_(owner), quick_end_seed_(quick_end_seed), state_(state),
      frame_(frame), host_(host) {
    if (!owner_) throw std::invalid_argument("Combat frame requires a session owner token");
}

float CombatSceneUpdateOwner::FrameScale() const { return frame_.FrameScale(); }

void CombatSceneUpdateOwner::AdvanceCombat(float delta) {
    if (!std::isfinite(delta) || delta < 0.f)
        throw std::invalid_argument("Combat frame requires finite nonnegative elapsed time");
    CombatSystemUpdate::Advance(owner_, delta, quick_end_seed_, state_, frame_);
}
void CombatSceneUpdateOwner::UpdateUI(double delta) { host_.UpdateCombatUi(delta); }
std::uint32_t CombatSceneUpdateOwner::State() { return state_.phase; }
bool CombatSceneUpdateOwner::Alternate() { return state_.alternate; }
std::uint32_t CombatSceneUpdateOwner::Result() { return state_.result; }
void CombatSceneUpdateOwner::CleanupScriptCache() { host_.CleanupCombatScriptCache(); }

std::uint32_t CombatSceneUpdateOwner::ConstructXmlDocument() {
    if (outcome_) throw std::logic_error("Combat outcome is already active");
    outcome_.emplace();
    return kOutcomeToken;
}
void CombatSceneUpdateOwner::RequireOutcome(std::uint32_t token) const {
    if (token != kOutcomeToken || !outcome_)
        throw std::logic_error("Combat outcome owner mismatch");
}
std::uint32_t CombatSceneUpdateOwner::DestroyXmlDocument(std::uint32_t token) {
    RequireOutcome(token);
    outcome_.reset();
    return 0u;
}
void CombatSceneUpdateOwner::WriteResult(std::uint32_t token, std::uint32_t result, bool) {
    RequireOutcome(token);
    if (result > 1u || outcome_->won)
        throw std::logic_error("Invalid or repeated CombatResult");
    // The original two lookup branches both write the same CombatResult key.
    outcome_->won = result != 0u;
}
void CombatSceneUpdateOwner::Transition(std::uint32_t next_state, std::uint32_t token) {
    RequireOutcome(token);
    if ((next_state != 1u && next_state != 7u) ||
        ((next_state == 1u) != outcome_->won.has_value()))
        throw std::logic_error("Combat transition does not match the outcome");
    host_.RequestCombatTransition(next_state, outcome_->won);
}

} // namespace pal4::portable
