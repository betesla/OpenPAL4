#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include "ui/game/ui_overlay_caption.h"

namespace pal4 {
class IMinimapIconRuntime;
class IMinimapRasterUpload;
namespace portable { class DrawOverlayView; }
using MinimapCaptionResolver = std::function<std::optional<UiOverlayCaption>(std::uint32_t)>;
// 0x40DF00, called by WorldState_Render before the UI (0x58EF7E).
// All addresses are borrowed; context points to the active RwCamera* slot.
void DrawNativeMinimap(std::uint32_t manager, std::uint32_t context,
                       IMinimapIconRuntime& icons, IMinimapRasterUpload& upload,
                       portable::DrawOverlayView* captions = nullptr,
                       const MinimapCaptionResolver& resolve = {});
}
