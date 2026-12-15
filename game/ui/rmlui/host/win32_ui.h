#pragma once
#include "ui/game/native_ui_presentation.h"
#include "ui/game/dialog_assets.h"
#include <functional>
#include <memory>
#include <string>
struct IDirect3DDevice9;
namespace pal4::rmlui {
// One game device/context for the native menu and Loading presentations.
// Creates a suspended native menu. The callback runs before ProcessMessage
// returns and may synchronously hide the menu and open a legacy child page.
std::unique_ptr<INativeUiPresentation> CreateWin32Ui(
    IDirect3DDevice9*, std::string assets, const std::string& log,
    std::function<void(int)> command, portable::UiReader original_images = {},
    std::function<bool()> picture_unlocked = {});
}
