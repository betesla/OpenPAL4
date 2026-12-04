#pragma once
#include "core/effects/effect_renderer.h"
#include "core/scene/world.h"
#include <map>
#include <memory>

namespace pal4::portable {
class EffectPlayback;class RenderBackend;
// One owner per effect group. Prepared commands borrow only this owner's GPU
// resources; all dynamic geometry and appearance are frozen until Draw/Clear.
class EffectGroupRenderer final {
public:
    struct ResourceSnapshot {Scene mesh;bool uploaded{};};
    using Snapshot=std::map<std::uint64_t,std::vector<ResourceSnapshot>>;
    explicit EffectGroupRenderer(RenderBackend&);
    ~EffectGroupRenderer();
    EffectGroupRenderer(const EffectGroupRenderer&)=delete;
    EffectGroupRenderer& operator=(const EffectGroupRenderer&)=delete;
    void BindPlayback(const EffectPlayback&);
    void Prepare(const EffectPlayback&,const std::array<float,16>& view_projection,
                 const std::array<float,3>& camera,EffectParticleLook look={});
    std::uint32_t Draw();
    void ClearQueued() noexcept;
    bool EmptyResources()const noexcept;
    std::size_t QueuedCount()const noexcept;
    Snapshot Capture()const;
    void Restore(const Snapshot&);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
