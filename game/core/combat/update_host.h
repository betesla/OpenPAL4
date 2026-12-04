#pragma once

#include "core/combat/combat_scene_update_owner.h"

namespace pal4::portable {
class ChapterApplicationStates;

class IChapterCombatUpdatePlatform {
public:
    virtual ~IChapterCombatUpdatePlatform() = default;
    virtual void UpdateCombatUi(double) = 0;
    virtual void CleanupCombatScriptCache() = 0;
    virtual void RequestAlternateFailureState() = 0;
};

// Owns the application-facing seam for 58AFD0. The Scene result is delivered
// by the application after Combat Update, while the alternate failure follows
// the distinct state-7 platform path.
class ChapterCombatUpdateHost final : public ICombatSceneUpdateHost {
public:
    ChapterCombatUpdateHost(ChapterApplicationStates&, const CombatSystemFrameState&,
                            IChapterCombatUpdatePlatform&);

    void UpdateCombatUi(double) override;
    void CleanupCombatScriptCache() override;
    void RequestCombatTransition(std::uint32_t, std::optional<bool>) override;

private:
    ChapterApplicationStates& application_;
    const CombatSystemFrameState& state_;
    IChapterCombatUpdatePlatform& platform_;
};
}
