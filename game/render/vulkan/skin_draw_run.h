#pragma once
#include <functional>

namespace pal4::vulkan {
// Only for contiguous, observer-free actor commands in a sorted scene queue.
void DrawSkinRun(const std::function<void()>& draws);
}
