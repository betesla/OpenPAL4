#pragma once
#include "core/base/frame_worker.h"
#include <switch.h>
#include <bit>
#include <cstring>

namespace pal4::switch_game {
namespace detail {
inline u64 frameWorkerCores{};
}
// The main thread sets the allowed mask before creating any workers. A
// worker only ever changes its own affinity, never the player's or system's.
inline void PreferFrameCore(bool recording) noexcept {
    const auto workers=detail::frameWorkerCores;
    if(!workers)return;
    const auto core=recording?static_cast<s32>(std::bit_width(workers)-1):std::countr_zero(workers);
    (void)svcSetThreadCoreMask(CUR_THREAD_HANDLE,core,workers);
}
// libnx threads may inherit the main thread's single-core mask. Keep the
// process entitlement and the game thread unchanged. The large DFF culler
// prefers the first free core; prefer the last one for Vulkan recording.
inline void ConfigureFrameWorkers() noexcept {
    u64 allowed{}, owner{};
    s32 preferred{};
    if (R_FAILED(svcGetInfo(&allowed, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0)) ||
        R_FAILED(svcGetThreadCoreMask(&preferred, &owner, CUR_THREAD_HANDLE))) return;
    detail::frameWorkerCores = allowed & ~owner;
    if (!detail::frameWorkerCores) return;
    portable::FrameWorker::SetThreadStartup([](const char *name) noexcept {
        PreferFrameCore(std::strcmp(name,"PAL4-VkRecord")==0);
    });
}
} // namespace pal4::switch_game
