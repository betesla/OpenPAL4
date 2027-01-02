#pragma once
#include "launcher/ui/home_navigation.h"

namespace pal4::apple::navigation {
// Button tags follow the shared visual order, not the enum's numeric values.
using launcher::ui::homeIndex;
using launcher::ui::HomeAction;
enum ButtonTag {
    Play=homeIndex(HomeAction::Play), Options=homeIndex(HomeAction::Settings),
    Imports=homeIndex(HomeAction::Data), ShowAbout=homeIndex(HomeAction::About),
    ShowHelp=homeIndex(HomeAction::Help), Quit=homeIndex(HomeAction::Exit),
    SendReport=launcher::ui::crashIndex, CheckVersion=launcher::ui::versionIndex,
    Theme=launcher::ui::themeIndex, NewVersion=launcher::ui::updateIndex,
    Resume=launcher::ui::resumeIndex, ActionCount
};

constexpr ButtonTag Target(int index, int dx, int dy, launcher::ui::HomeVisibility visibility) {
    return ButtonTag(launcher::ui::moveHome(index, dx, dy, visibility));
}
} // namespace pal4::apple::navigation
