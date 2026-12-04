#include "core/combat/update_host.h"

#include "core/scene/application_states.h"

#include <stdexcept>

namespace pal4::portable {
ChapterCombatUpdateHost::ChapterCombatUpdateHost(ChapterApplicationStates& application,
    const CombatSystemFrameState& state, IChapterCombatUpdatePlatform& platform)
    : application_(application), state_(state), platform_(platform) {}

void ChapterCombatUpdateHost::UpdateCombatUi(double elapsed) {
    platform_.UpdateCombatUi(elapsed);
}

void ChapterCombatUpdateHost::CleanupCombatScriptCache() {
    platform_.CleanupCombatScriptCache();
}

void ChapterCombatUpdateHost::RequestCombatTransition(std::uint32_t next, std::optional<bool> won) {
    if (next == 1u && won.has_value()) {
        if (*won != (state_.result != 0u))
            throw std::logic_error("CombatResult XML disagrees with the live CombatSystem result");
        // Original 58EF30 ignores the temporary XML. Scene reads result +504
        // and distinguishes the two nonzero values.
        application_.DeferSceneResult({state_.result});
    } else if (next == 7u && !won.has_value()) {
        if (application_.CurrentStateId() != 3u)
            throw std::logic_error("Combat alternate failure requires an active battle");
        platform_.RequestAlternateFailureState();
    } else {
        throw std::invalid_argument("Combat outcome does not match its destination state");
    }
}
}
