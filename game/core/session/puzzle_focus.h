#pragma once

namespace pal4 {
// Original UiPropertyGrid navigation: scan from the leading edge along the
// tile's origin lane, then try parallel lanes in +1, -1, +2, -2 ... order.
// Both board implementations use x first, even in the native "row" array.
template<class Lookup>
auto PuzzleNeighbor(int x, int y, int width, int height, int boardWidth, int boardHeight,
                    bool horizontal, bool backward, Lookup lookup) {
    const int lanes = horizontal ? boardHeight : boardWidth;
    const int length = horizontal ? boardWidth : boardHeight;
    const int origin = horizontal ? y : x;
    const int border = horizontal ? (backward ? x - 1 : x + width)
                                  : (backward ? y - 1 : y + height);
    for (int d = 0; d < lanes; ++d) {
        const int sides = d == 0 ? 1 : 2;
        for (int side = 0; side < sides; ++side) {
            const int lane = origin + (side ? -d : d);
            if (lane < 0 || lane >= lanes) continue;
            for (int i = border; i >= 0 && i < length; i += backward ? -1 : 1) {
                if (auto id = horizontal ? lookup(i, lane) : lookup(lane, i)) return id;
            }
        }
    }
    return decltype(lookup(x, y)){};
}
} // namespace pal4
