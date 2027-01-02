#pragma once

#include <cstddef>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace pal4::performance {
// Values are per leader, per scene (patrol), per raster (upload/warm),
// and per effect pool respectively. They are not a global memory limit.
struct Policy {
    std::size_t leaderClipBytes, leaderMovementWarmBytes;
    bool retainLeaderMovement;
    std::size_t patrolBytes, patrolMemberBytes, patrolReads;
    bool reuseUploads, reuseEffects, preferOptimalCached, preferOptimalUi;
    std::size_t uploadBudgetBytes, uploadSlots, uploadMaxBytes;
    std::size_t effectTextureSlots, effectTextureMaxBytes;
    std::size_t warmTextureBytes;
    unsigned warmTextureFrames;
};

inline constexpr std::size_t KiB=1024, MiB=1024*KiB;
inline constexpr Policy handheld{
    .leaderClipBytes=3*MiB, .leaderMovementWarmBytes=256*KiB, .retainLeaderMovement=true,
    .patrolBytes=4*MiB, .patrolMemberBytes=256*KiB, .patrolReads=8,
    .reuseUploads=true, .reuseEffects=true, .preferOptimalCached=true, .preferOptimalUi=true,
    .uploadBudgetBytes=2*MiB, .uploadSlots=16, .uploadMaxBytes=512*KiB,
    .effectTextureSlots=256, .effectTextureMaxBytes=512*KiB,
    .warmTextureBytes=16*MiB, .warmTextureFrames=900
};
inline constexpr Policy android{
    .leaderClipBytes=3*MiB, .leaderMovementWarmBytes=256*KiB, .retainLeaderMovement=true,
    .patrolBytes=2*MiB, .patrolMemberBytes=256*KiB, .patrolReads=4,
    .reuseUploads=true, .reuseEffects=true, .preferOptimalCached=true, .preferOptimalUi=false,
    .uploadBudgetBytes=MiB, .uploadSlots=8, .uploadMaxBytes=512*KiB,
    .effectTextureSlots=256, .effectTextureMaxBytes=512*KiB,
    .warmTextureBytes=8*MiB, .warmTextureFrames=450
};
inline constexpr Policy desktop{
    .leaderClipBytes=3*MiB, .leaderMovementWarmBytes=256*KiB, .retainLeaderMovement=true,
    .patrolBytes=4*MiB, .patrolMemberBytes=256*KiB, .patrolReads=8,
    .reuseUploads=true, .reuseEffects=true, .preferOptimalCached=true, .preferOptimalUi=false,
    .uploadBudgetBytes=4*MiB, .uploadSlots=24, .uploadMaxBytes=MiB,
    .effectTextureSlots=512, .effectTextureMaxBytes=MiB,
    .warmTextureBytes=32*MiB, .warmTextureFrames=900
};
// Preserve the prior behavior on ports without a tuned profile.
inline constexpr Policy fallback{
    .leaderClipBytes=3*MiB, .leaderMovementWarmBytes=256*KiB, .retainLeaderMovement=false,
    .patrolBytes=0, .patrolMemberBytes=0, .patrolReads=0,
    .reuseUploads=false, .reuseEffects=false, .preferOptimalCached=false, .preferOptimalUi=false,
    .uploadBudgetBytes=0, .uploadSlots=1, .uploadMaxBytes=0,
    .effectTextureSlots=1, .effectTextureMaxBytes=0,
    .warmTextureBytes=0, .warmTextureFrames=120
};

// Separate value profiles even when the initial budgets coincide. In
// particular, don't assume desktop Vulkan tiling is suitable for Metal.
inline constexpr Policy windows=desktop;
inline constexpr Policy linuxDesktop=desktop;
inline constexpr Policy macOS=fallback;
inline constexpr Policy iOS=fallback;
// [PAL4_OHOS 启用] 鸿蒙 Maleoon 驱动上 linear tiling 上传要排空整条图形队列，
// 因此与 Android 共用移动预算但强制 UI 与场景缓存都走 optimal tiling + fence 异步上传。
inline constexpr Policy ohos={.leaderClipBytes=android.leaderClipBytes,
    .leaderMovementWarmBytes=android.leaderMovementWarmBytes,
    .retainLeaderMovement=android.retainLeaderMovement,
    .patrolBytes=android.patrolBytes,.patrolMemberBytes=android.patrolMemberBytes,.patrolReads=android.patrolReads,
    .reuseUploads=android.reuseUploads,.reuseEffects=android.reuseEffects,
    .preferOptimalCached=true,.preferOptimalUi=true,
    .uploadBudgetBytes=android.uploadBudgetBytes,.uploadSlots=android.uploadSlots,.uploadMaxBytes=android.uploadMaxBytes,
    .effectTextureSlots=android.effectTextureSlots,.effectTextureMaxBytes=android.effectTextureMaxBytes,
    .warmTextureBytes=android.warmTextureBytes,.warmTextureFrames=android.warmTextureFrames};

#if defined(__SWITCH__)
inline constexpr auto policy=handheld;
#elif defined(__ANDROID__)
inline constexpr auto policy=android;
#elif defined(PAL4_OHOS)
inline constexpr auto policy=ohos;
#elif defined(_WIN32)
inline constexpr auto policy=windows;
#elif defined(__linux__)
inline constexpr auto policy=linuxDesktop;
#elif defined(__APPLE__) && TARGET_OS_IPHONE
inline constexpr auto policy=iOS;
#elif defined(__APPLE__)
inline constexpr auto policy=macOS;
#else
inline constexpr auto policy=fallback;
#endif
} // namespace pal4::performance
