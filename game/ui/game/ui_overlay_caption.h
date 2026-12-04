#pragma once
#include <cstdint>

namespace pal4 {
// Presentation semantics supplied by the actual game event, never inferred
// from a texture name. Animation bounds/alpha remain owned by that event.
struct UiOverlayCaption {
    enum class Kind : std::uint32_t { combat_rank, combat_victory, combat_defeat, minimap_service, game_over };
    Kind kind{};
    std::uint32_t variant{};
    enum class Space : std::uint32_t { source_canvas, physical };
    Space space{Space::source_canvas};
    bool operator==(const UiOverlayCaption&) const = default;
};
}
