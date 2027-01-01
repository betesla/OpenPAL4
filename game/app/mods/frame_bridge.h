#pragma once
#include "combat_bridge.h"
#include "core/mods/frame.h"
#include <nlohmann/json.hpp>

namespace pal4::mods::v2 {
using Transport=bool(*)(const char*,Pal4FrameV2&) noexcept;
void install(const nlohmann::json& lock,Transport send);
void clear() noexcept;
}
