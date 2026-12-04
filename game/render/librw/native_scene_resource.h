#pragma once
#include "pal4_pipeline.h"
#include "spatial_atomic.h"
#include "core/scene/scene_renderer.h"
#include <functional>
#include <memory>
#include <vector>
#include <optional>
namespace rw {struct Frame;struct Atomic;}
namespace pal4::graphics {
class NativeSceneResource {
public:
    NativeSceneResource(const portable::Scene&,const std::vector<rw::Texture*>&);
    ~NativeSceneResource();
    std::size_t AtomicCount() const;
    std::size_t AlphaQueueAtomicCount() const;
    std::shared_ptr<const portable::ClumpDistanceSource> DistanceSource() const;
    using SpatialAtomic=pal4::graphics::SpatialAtomic;
    std::vector<SpatialAtomic> SpatialAtomics() const;
    rw::Frame* RegisterSpatialRoot();
    std::vector<rw::Frame*> RuntimeFrames()const;
    std::vector<rw::Atomic*> RuntimeAtomics()const;
    void Render(std::shared_ptr<Pal4Pipeline>,std::span<const portable::DrawAppearance>,
                const portable::SceneRenderOptions&,
                const std::function<Pal4MaterialState(std::size_t)>&,
                std::optional<std::size_t> atomic={});
private:
    struct Impl;std::shared_ptr<Impl> impl_;
};
}
