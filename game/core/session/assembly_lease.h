#pragma once
#include <cstdint>
#include <functional>

namespace pal4::portable {
struct ChapterHost;
// The app owns all GPU objects. This callback performs a bounded draw only,
// after the actual player was submitted and before the scene queues close.
struct AssemblyLease {
    ChapterHost* host{};
    std::function<void(std::uint32_t)> draw;
    std::uint32_t replace{~0u}; // transient visual proxy; never a saved actor
};
inline thread_local AssemblyLease* assemblyLease{};
// A skin owns only a replacement draw, not gameplay, movement or pose.
// The original binding and its shadow stay alive throughout preview.
struct PlayerSkinLease {
    ChapterHost* host{};
    std::function<bool(std::uint32_t)> submit;
};
inline thread_local PlayerSkinLease* playerSkinLease{};
}
