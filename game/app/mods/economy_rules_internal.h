#pragma once
#include "content_provider.h"
#include "core/inventory/trade_policy.h"
#include "core/saves/layer_bindings.h"

namespace pal4::mods::economy {
struct Plan { TextContent base;std::optional<TextContent> market; };
std::optional<Plan> Active();
portable::TradePolicy Compile(const Plan&,portable::SaveLayers&);
}
