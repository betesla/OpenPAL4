#pragma once
#include "core/mods/battle_port.h"
#include <memory>
namespace pal4::sdl_game {struct ChapterCombatLiveBattleInputs;}
namespace pal4::portable {class ChapterCombatQuickEnd;}
namespace pal4::mods {
std::unique_ptr<BattlePort> OpenBattleSession(sdl_game::ChapterCombatLiveBattleInputs&,
                                              portable::ChapterCombatQuickEnd&);
}
