#include "core/combat/combat_scene_update_owner.h"
#include "core/combat/encounter_scope.h"
#include "core/mods/battle_port.h"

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
    // Native entry and result phases remain authoritative. The replacement
    // exclusively owns the playable interval, including turn clocks and AI.
    if (mods::battlePort && mods::battlePort->advance(state_,delta)) {
        // Same presentation contract as phase 6. Never advance native
        // system scripts/ATB, input or AI while the replacement owns them.
        if (state_.phase>=1u && state_.phase<=6u) {
            if (!state_.inactive) frame_.UpdateGameObject(delta);
            frame_.UpdateActorData(delta);
        }
        return;
    }
    CombatSystemUpdate::Advance(owner_, delta, quick_end_seed_, state_, frame_);
}
void CombatSceneUpdateOwner::UpdateUI(double delta) {
    if (!mods::battlePort || !mods::battlePort->visible()) host_.UpdateCombatUi(delta);
}
std::uint32_t CombatSceneUpdateOwner::State() { return state_.phase; }
bool CombatSceneUpdateOwner::Alternate() {
    // A terminal loss normally drops the script cache. A scoped encounter
    // must instead report the original zero result through Scene, leaving
    // the pending caller alive to choose its loss continuation.
    if(encounterReturnFrame==&state_ && !state_.result)return false;
    return state_.alternate;
}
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
