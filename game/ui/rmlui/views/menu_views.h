#pragma once
#include "ui/game/menu_view.h"
#include <memory>
#include <string>

namespace Rml { class Context; }
namespace pal4::rmlui {
// Context and renderer are host-owned and must outlive these views. The host
// performs RmlUi startup, font loading, viewport resize and GPU state restore.
// asset_root is the development converter output, not a deployment contract.
// Use a dedicated menu/loading context. AbandonGraphics stops view operations;
// the host must also abandon the renderer's GPU handles before destroying the
// views/context after context loss. GPU recovery is not implemented here.
std::unique_ptr<portable::MainMenuView> CreateMainMenuView(
    Rml::Context& context, std::string asset_root);
std::unique_ptr<portable::LoadingView> CreateLoadingView(
    Rml::Context& context, std::string asset_root);
} // namespace pal4::rmlui
