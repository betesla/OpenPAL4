#pragma once

#include <cstdint>
#include <memory>

namespace pal4 {
namespace portable { class DrawOverlayView; }

// Original Logo/System side decorations, carried by an ordinary overlay batch.
// The state lifecycle owns visibility; the borrowed presentation owns graphics.
class NativeUiEdgeDecorations final {
public:
    NativeUiEdgeDecorations(std::uint32_t width, std::uint32_t height,
                             std::shared_ptr<portable::DrawOverlayView>);
    void SetVisible(bool enabled);
    [[nodiscard]] bool Visible() const noexcept { return visible_; }
private:
    bool supported_{}, visible_{};
    std::shared_ptr<portable::DrawOverlayView> batch_;
};
}  // namespace pal4
