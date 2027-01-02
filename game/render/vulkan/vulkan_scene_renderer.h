#pragma once

#include "core/scene/scene_world_renderer.h"

namespace pal4::vulkan {
class AtomicSubmission;
class Host;
struct VulkanDffCullStats {
    std::size_t tested{}, culled{}, fallback{}, batchUsed{}, batchVerified{}, batchMismatch{};
    std::size_t immediateSubmissions{},queuedSubmissions{},cacheHits{},cacheMisses{},queueCacheHits{},queueCacheMisses{};
    std::size_t foliagePairs{},foliageBoundPairs{};
};
VulkanDffCullStats LastVulkanDffCullStats() noexcept;
struct VulkanBspCullStats {
    std::size_t totalSectors{},visibleSectors{},totalDraws{},visibleDraws{},mergedRuns{},drawsEliminated{};
    bool active{};
    std::size_t immediateSubmissions{},queuedSubmissions{};
};
// Last world pass on this thread; zero/inactive when no valid camera is bound.
VulkanBspCullStats LastVulkanBspCullStats() noexcept;
std::unique_ptr<portable::SceneRenderer> CreateVulkanSceneRenderer(AtomicSubmission* submission=nullptr);
std::unique_ptr<portable::SceneRenderer> CreateSurfaceSceneRenderer(AtomicSubmission&,Host&);
std::unique_ptr<portable::SceneWorldRenderer> CreateVulkanSceneWorldRenderer(
    portable::SceneRenderer&, std::span<portable::SceneRenderer* const>,
    portable::WorldRenderOrder);
}
