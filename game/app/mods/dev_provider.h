#pragma once

#include <string>

namespace pal4::mods {
// On the game thread only. Never creates a provider. Both strings are UTF-8 JSON.
[[nodiscard]] std::string DevRequest(const std::string& request);
} // namespace pal4::mods
