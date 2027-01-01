#pragma once
#include "../../core/extensions/presentation/clock.h"
#include <algorithm>
#include <cmath>

namespace pal4::sdl_game {
// Bound catch-up after stalls; never carry background/suspend time forward.
struct FrameStepPlan { unsigned count; float seconds; };
inline FrameStepPlan PlanFrameSteps(float elapsed, bool fixed_test, bool fast_forward) {
    const auto clock=pal4::presentation::ClockLease::Current();
    if (!std::isfinite(elapsed) || elapsed < 0.f) elapsed = 0.f;
    if (fixed_test) return {fast_forward ? clock.fastSteps : 1u, clock.stepMs/1000.f};
    const auto slice=clock.sliceMs/1000.f;
    if (fast_forward) return {clock.fastSteps, std::min(elapsed, slice)};
    const float total = std::min(elapsed, clock.maxFrameMs/1000.f);
    const auto limit=(clock.maxFrameMs+clock.sliceMs-1u)/clock.sliceMs;
    const auto count = std::clamp(static_cast<unsigned>(std::ceil(total/slice)),1u,limit);
    return {count, total/count};
}
}
