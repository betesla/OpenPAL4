#pragma once

#include <cstdint>
#include <optional>

namespace pal4::switch_game {
// Native handheld coordinates, independent of the resolution of the VI surface.
inline constexpr int touchWidth = 1280, touchHeight = 720;
struct Tap { int x, y; };

// No virtual controller, repeated hold, swipe or drag. A gesture is committed
// on release only; a second contact invalidates it until all fingers are up.
class TapGesture {
    std::optional<Tap> origin;
    std::uint32_t finger{};
    bool blocked = true; // ignore fingers already held when a screen opened
public:
    std::optional<Tap> sample(int count, std::uint32_t id = 0, int x = 0, int y = 0) {
        if (count == 0) {
            const auto result = origin;
            origin.reset();
            blocked = false;
            return result;
        }
        if (blocked || count != 1 || x < 0 || y < 0 || x >= touchWidth || y >= touchHeight ||
            (origin && (finger != id || (x-origin->x)*(x-origin->x) + (y-origin->y)*(y-origin->y) > 24*24))) {
            blocked = true;
            origin.reset();
        } else if (!origin) {
            origin = Tap{x, y};
            finger = id;
        }
        return {};
    }
};
} // namespace pal4::switch_game
