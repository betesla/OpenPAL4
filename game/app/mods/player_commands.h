#pragma once
#include "core/session/interaction.h"
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace pal4::mods {
bool ReadMountedInteractions(interaction::Rules& result);

namespace wardrobe {
struct PanelEvent;
std::optional<std::filesystem::path> PanelRoot(std::string_view owner,std::string_view handler);
std::string DispatchPanelAction(const PanelEvent& event);
}
}
