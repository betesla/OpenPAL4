#pragma once
#include "core/characters/player_display_settings.h"
#include <functional>
#include <memory>
#include <string>
namespace Rml { class Context; }
namespace pal4::rmlui {
enum class DisplaySettingsOwnership { app, system };
using SelectInterfaceLanguage = std::function<std::vector<portable::PlayerSettingOption>(int)>;
std::unique_ptr<portable::PlayerSettingsView> CreatePlayerSettingsView(
    Rml::Context&,std::string asset_root,DisplaySettingsOwnership=DisplaySettingsOwnership::app,
    SelectInterfaceLanguage selectLanguage={},std::function<void()> onClick={});
}
