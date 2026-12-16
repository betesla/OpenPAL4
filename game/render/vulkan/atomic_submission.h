#pragma once

#include "atomic_raster.h"
#ifdef __SWITCH__
#include "static_lease_tracker.h"
#endif
#include <unordered_map>
#include <optional>
namespace rw { struct Texture; struct Atomic; namespace vulkan { struct AtomicSubmission; enum class AtomicPipeline; } }

namespace pal4::vulkan {
struct VulkanStaticPreparationStats {std::uint64_t converted{},admitted{},rejected{};double waitMs{},bspMs{},dffMs{},cpuMs{},gpuMs{};};
VulkanStaticPreparationStats LastVulkanStaticPreparationStats() noexcept;
void ResetVulkanStaticPreparationStats() noexcept;
void SetVulkanStaticPreparationStages(double wait,double bsp,double dff) noexcept;
// Scoped scene material state, borrowed only during synchronous Atomic::render.
class ScopedAtomicLightmap final {
public:
    ScopedAtomicLightmap(rw::Texture*,std::array<float,4> scale,float alphaCutoff=-1.f,int blend=-1,int culling=0,bool sky=false,bool uvAlreadyApplied=false);
    ~ScopedAtomicLightmap();
    ScopedAtomicLightmap(const ScopedAtomicLightmap&)=delete;
    ScopedAtomicLightmap& operator=(const ScopedAtomicLightmap&)=delete;
private:
    rw::Texture* previous_{};std::array<float,4> previousScale_{};float previousCutoff_{};int previousBlend_{};int previousCulling_{};bool previousSky_{};bool previousUvOverride_{};
};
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
    bool PrimeStaticMesh(rw::Atomic&,const void*,const std::shared_ptr<void>&,
                         std::optional<std::size_t> meshIndex={},const AtomicMesh* prepared=nullptr);
#endif
#ifdef __SWITCH__
    // Draw only an already-owned, compatible DFF cache entry. False means
    // the caller must execute the original librw path.
    static bool TrySubmitCachedDff(rw::Atomic&,std::weak_ptr<void>,const void*,std::size_t,
                                   const std::array<std::uint8_t,4>&);
#endif
    // Count of non-finite uploaded vertex UV components replaced across draws.
    std::uint64_t ReplacedUvComponents() const noexcept { return replacedUvComponents_; }
    std::uint64_t StaticDffCacheHits() const noexcept { return staticDffCacheHits_; }
    void SetViewProjection(const std::array<float, 16>& matrix) noexcept { viewProjection_ = matrix; hasViewProjection_ = true; }

private:
    static void Submit(void*, rw::Atomic*, rw::vulkan::AtomicPipeline);
    void PrepareFrame();
    void DrawMesh(AtomicMesh&,const void*,const std::shared_ptr<void>&,float defaultAlphaCutoff=-1.f);
    struct CachedMesh {std::weak_ptr<void> lease;AtomicMesh mesh;};
    std::unordered_map<const void*,CachedMesh> staticMeshes_;
#ifdef __SWITCH__
    StaticLeaseTracker staticLeaseTracker_;
    AtomicMesh skinScratch_;
#endif
    AtomicRaster& raster_;
    std::array<float, 16> viewProjection_{};
    std::array<std::uint32_t,2> effectViewport_{};
    bool hasViewProjection_{};
    bool reduceDetail_{};
    portable::RenderDevice* device_{};
    std::uint64_t preparedFrame_{},replacedUvComponents_{},staticDffCacheHits_{};
};
}
