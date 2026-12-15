#pragma once
#include <algorithm>
#include <cmath>

namespace pal4::sdl_game {
// Bound catch-up after stalls; never carry background/suspend time forward.
struct FrameStepPlan { unsigned count; float seconds; };
inline FrameStepPlan PlanFrameSteps(float elapsed, bool fixed_test, bool fast_forward) {
    if (!std::isfinite(elapsed) || elapsed < 0.f) elapsed = 0.f;
    if (fixed_test) return {fast_forward ? 10u : 1u, .017f};
    if (fast_forward) return {10u, std::min(elapsed, .05f)};
    const float total = std::min(elapsed, .15f);
    const auto count = std::max(1u, static_cast<unsigned>(std::ceil(total / .05f)));
    return {std::min(count, 3u), total / std::min(count, 3u)};
}
}
