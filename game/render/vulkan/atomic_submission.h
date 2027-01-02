#pragma once

#include "atomic_raster.h"
#include "atomic_lightmap.h"
#include "atomic_clip_visibility.h"
#ifdef __SWITCH__
#include "static_scene_run.h"
#include "static_mesh_cache.h"
#include "scene_lod.h"
#include "duplicate_card.h"
#include "bsp_coverage.h"
#include "bsp_backdrop_bounds.h"
#include "bsp_packet.h"
#endif
#ifdef PAL4_VULKAN_STATIC_CACHE
#include "static_lease_tracker.h"
#endif
#include <unordered_map>
#include <optional>
namespace rw { struct Texture; struct Atomic; namespace vulkan { struct AtomicSubmission; enum class AtomicPipeline; } }

namespace pal4::vulkan {
struct FoliageSlot;
class StaticMeshHint;
#ifdef __SWITCH__
struct FoliageStats {std::uint64_t pairedCards{},skippedCards{};};
FoliageStats LastFoliageStats() noexcept;
#endif
struct VulkanStaticPreparationStats {
    std::uint64_t converted{},admitted{},rejected{},dffVertices{},dffUniqueVertices{};
    double waitMs{},bspMs{},dffMs{},cpuMs{},gpuMs{};
};
VulkanStaticPreparationStats LastVulkanStaticPreparationStats() noexcept;
void ResetVulkanStaticPreparationStats() noexcept;
void SetVulkanStaticPreparationStages(double wait,double bsp,double dff) noexcept;
// Immutable BSP geometry lease; absent for animated UVs and actors.
class ScopedStaticAtomic final {
public:
    explicit ScopedStaticAtomic(std::weak_ptr<void> lease);
    ScopedStaticAtomic(std::weak_ptr<void> lease,const void* key,std::size_t meshIndex);
    ~ScopedStaticAtomic();
    ScopedStaticAtomic(const ScopedStaticAtomic&)=delete;
    ScopedStaticAtomic& operator=(const ScopedStaticAtomic&)=delete;
private:std::weak_ptr<void> previous_;const void* previousKey_{};std::size_t previousMesh_{};
};
// Owned by the renderer, and kept alive until the librw engine closes.
// The projection must use Vulkan's clip-space conventions.
class AtomicSubmission final {
public:
    explicit AtomicSubmission(AtomicRaster& raster) : raster_(raster) {}
    AtomicSubmission(AtomicRaster& raster, portable::RenderDevice& device) : raster_(raster), device_(&device) {}
    // Actor rendering is also used by the world. Only effect models
    // inherit the half-pixel convention of the particle renderer.
    class EffectViewport final {
    public:
        EffectViewport(AtomicSubmission& owner,std::uint32_t width,std::uint32_t height)
            : owner_(owner), previous_(owner.effectViewport_) {
            owner_.effectViewport_={width,height};
        }
        ~EffectViewport(){owner_.effectViewport_=previous_;}
        EffectViewport(const EffectViewport&)=delete;
        EffectViewport& operator=(const EffectViewport&)=delete;
    private:
        AtomicSubmission& owner_;
        std::array<std::uint32_t,2> previous_;
    };
    rw::vulkan::AtomicSubmission Callback() noexcept;
    void SetReducedDetail(bool enabled) noexcept {reduceDetail_=enabled;}
    bool ReduceDistantDetail() const noexcept {return reduceDetail_;}
#ifdef __SWITCH__
    void BeginStaticPreparation();
    bool InFrontOfSky(const BspBackdropBounds& bounds) const;
    void PrimeStaticTexture(rw::Texture* texture){raster_.PrimeStaticTexture(texture);}
    void PrefetchStaticMesh(const void* key,const StaticMeshHint&) noexcept;
    bool PrimeStaticMesh(rw::Atomic&,const void*,const std::shared_ptr<void>&,
                         std::optional<std::size_t> meshIndex={},const AtomicMesh* prepared=nullptr,
                         rw::Texture* bspLightmap=nullptr,BspCoverageBuilder* coverage=nullptr,
                         BspPacketBounds* bounds=nullptr);
    // Only synchronous private BSP lists; a miss uses the regular RW path.
    bool TrySubmitBsp(rw::Atomic&,const std::shared_ptr<void>&,const void* key,StaticMeshHint&,
                      const BspPacketBounds&,const std::array<std::uint8_t,4>& color,
                      rw::Texture* light,const std::array<float,4>& scale,float cutoff,int blend,int culling);
#endif
#ifdef PAL4_VULKAN_STATIC_CACHE
    // Draw only an already-owned, compatible static cache entry. False means
    // the caller must execute the original librw path.
    static bool TrySubmitCachedScene(rw::Atomic&,const std::shared_ptr<void>&,const void*,std::size_t,
                                   const std::array<std::uint8_t,4>&,const FoliageSlot* foliage=nullptr,
                                   StaticMeshHint* hint=nullptr);
#endif
    // Count of non-finite uploaded vertex UV components replaced across draws.
    std::uint64_t ReplacedUvComponents() const noexcept { return replacedUvComponents_; }
    std::uint64_t StaticDffCacheHits() const noexcept { return staticDffCacheHits_; }
    void SetViewProjection(const std::array<float, 16>& matrix) noexcept {
#ifdef __SWITCH__
        StaticSceneRun::Invalidate(this);
        bspView_.Reset();
        skinProjection_.Reset();
#endif
        viewProjection_ = matrix;
        hasViewProjection_ = true;
    }

private:
    friend struct SkinDrawPacket;
    static void Submit(void*, rw::Atomic*, rw::vulkan::AtomicPipeline);
    void PrepareFrame();
#ifdef __SWITCH__
    using CachedClip = StaticClipBounds;
#else
    using CachedClip = StaticClipResult;
#endif
    struct CachedMesh {
        std::weak_ptr<void> lease;
        AtomicMesh mesh;
#ifdef PAL4_VULKAN_STATIC_CACHE
        CachedClip clip;
#endif
#ifdef __SWITCH__
        const void* leaseAddress{};
        SceneLodChoice choice;
        DuplicateCard card;
        bool solidVertices{};
        bool staticProp{};
        StaticMeshHint bufferHint;
        BspCoverage coverage;
#endif
    };
    // A culled mesh is not valid evidence for a paired foliage card.
    bool DrawMesh(AtomicMesh&,const void*,const std::shared_ptr<void>&,bool skin=false,CachedMesh* cached=nullptr,
                    std::span<const std::array<float,4>> prepared={},std::uint64_t bindIdentity=0);
#ifdef __SWITCH__
    ScenePoseProduct skinProjection_;
    BspPacketView bspView_;
    bool detailPass_{};
    VkExtent2D detailExtent_{};
#endif
#ifdef __SWITCH__
    StaticMeshCache<CachedMesh> staticMeshes_;
#else
    std::unordered_map<const void*,CachedMesh> staticMeshes_;
#endif
#ifdef PAL4_VULKAN_STATIC_CACHE
    StaticLeaseTracker staticLeaseTracker_;
#endif
    // DrawMesh uploads synchronously; retain capacity, never a previous pose.
    AtomicMesh skinScratch_;
    SkinRows skinRows_;
    AtomicRaster& raster_;
    std::array<float, 16> viewProjection_{};
    std::array<std::uint32_t,2> effectViewport_{};
    bool hasViewProjection_{};
    bool reduceDetail_{};
    portable::RenderDevice* device_{};
    std::uint64_t preparedFrame_{},replacedUvComponents_{},staticDffCacheHits_{};
};
}
