#pragma once
#include <atomic>
namespace pal4::portable {
// One transient scene owns its SDL mixer channel until explicit stop.
inline std::atomic<int> sceneAudioReservedChannel{-1};
}
