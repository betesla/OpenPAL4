#pragma once
#include <memory>
namespace pal4 {struct CombatSystemFrameState;}
namespace pal4::portable {
struct OriginalCombatData;
struct ChapterHost;
// The application is lazy, then reused by all subsequent fights. The
// catalog is owned by the factory's skill context, not by the script.
struct EncounterTarget {
    ChapterHost* host{};
    std::weak_ptr<OriginalCombatData> catalog;
    const CombatSystemFrameState* frame{};
};
inline thread_local EncounterTarget encounterTarget;
inline thread_local void (*encounterOverlay)(ChapterHost&,const EncounterTarget&){};
inline thread_local ChapterHost* encounterOwner{};
// The scoped fight returns a loss to the suspended caller, not Game Over.
// Compare identity, never dereference a borrowed frame after it retires.
inline thread_local const CombatSystemFrameState* encounterReturnFrame{};
}
