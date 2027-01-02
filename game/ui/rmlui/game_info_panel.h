#pragma once

#include "core/base/time_formatter.h"
#include "core/inventory/inventory.h"
#include "core/session/game_clock.h"
#include "ui/game/control_page_view.h"
#include <bit>
#include <string>

namespace pal4::sdl_game {

// Both owners display the current balance, not the selected recipe price.
inline void UpdateGameInfo(portable::ControlPageView& panel,
                           const portable::Inventory& inventory,
                           const portable::GameClock& clock) {
    const auto elapsed=clock.Elapsed();
    panel.SetText("staticMoney",std::to_string(inventory.Money()));
    panel.SetText("staticTimeInfo",TimeFormatter::FormatSeconds(std::bit_cast<int>(elapsed+clock.Offset())));
    panel.SetText("staticGameTimeInfo",TimeFormatter::FormatSeconds(std::bit_cast<int>(elapsed)));
}

}  // namespace pal4::sdl_game
