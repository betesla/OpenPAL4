#pragma once
#include "ui/game/draw_overlay_view.h"
#include <cstdint>
#include <string>
namespace pal4::rmlui::test {
// Read actual rendered semantics, not the metadata of the retired word image.
inline std::uint64_t CaptionRenderCount(const portable::DrawOverlaySnapshot& snapshot,
                                       UiOverlayCaption::Kind kind, unsigned variant = 0) {
    const auto key = std::to_string(static_cast<unsigned>(kind)) + ":" + std::to_string(variant);
    const auto found = snapshot.rendered_captions.find(key);
    return found == snapshot.rendered_captions.end() ? 0 : found->second;
}
}
