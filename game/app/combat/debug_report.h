#pragma once
#include <iosfwd>

namespace pal4::portable { class CombatRoster; class CombatWorldScene; }
namespace pal4::sdl_game {
struct CombatInputObservation;
// Observes the borrowed live combat world during an idle game-thread boundary.
// Does not synchronize frames or advance playback. Cached LTMs can be stale.
void WriteCombatDebugReport(std::ostream&, const CombatInputObservation&,
                            portable::CombatWorldScene*,const portable::CombatRoster* roster=nullptr);
}
