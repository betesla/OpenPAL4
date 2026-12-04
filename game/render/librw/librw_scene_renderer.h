#pragma once
#include "core/scene/scene_renderer.h"
#include "core/scene/scene_world_renderer.h"
#include "core/effects/render_frame_runtime_state.h"
#include <optional>
#include <memory>

namespace rw { struct World;struct Frame;struct Atomic; }
namespace pal4::graphics {
class LibrwActorRenderer;
class Pal4Pipeline;
// Device-composition boundary only. The caller owns a started librw device and
// World; destroy these scene resources before stopping that device.
class LibrwSceneRenderer final : public portable::SceneRenderer {
public:
    explicit LibrwSceneRenderer(rw::World& world);
    LibrwSceneRenderer(rw::World& world, std::shared_ptr<Pal4Pipeline> pipeline);
    ~LibrwSceneRenderer() override;
    LibrwSceneRenderer(const LibrwSceneRenderer&) = delete;
    LibrwSceneRenderer& operator=(const LibrwSceneRenderer&) = delete;
    void Build(const portable::Scene& scene) override;
    void Render(std::span<const portable::DrawAppearance> appearance={},
                const portable::SceneRenderOptions& options={}) override;
    const portable::SceneRenderStats& stats() const override;
    std::shared_ptr<const portable::ClumpDistanceSource> DistanceSource() const override;
    // Backend coordinator only; never exposed through the game-facing API.
    std::vector<rw::Frame*> RuntimeFrames()const;
    std::vector<rw::Atomic*> RuntimeAtomics()const;
    portable::RenderSceneFrameState RuntimeFrameIdentity()const;
    std::unique_ptr<portable::SceneWorldRenderer> CreateWorld(
        std::span<LibrwSceneRenderer* const>,portable::WorldRenderOrder);
private:
    friend class LibrwSceneWorldRenderer;
    struct Impl;
    std::shared_ptr<Impl> impl_;
    explicit LibrwSceneRenderer(std::shared_ptr<Impl>);
    void ValidateFrame(std::span<const portable::DrawAppearance>,const portable::SceneRenderOptions&) const;
    void RenderSubset(std::span<const portable::DrawAppearance>,const portable::SceneRenderOptions&,
                      std::optional<std::size_t> atomic={},
                      std::optional<std::pair<std::size_t,std::size_t>> draws={});
};
std::unique_ptr<portable::SceneRenderer> CreateLibrwSceneRenderer(rw::World& world);
std::unique_ptr<portable::SceneRenderer> CreateLibrwSceneRenderer(rw::World& world, std::shared_ptr<Pal4Pipeline> pipeline);
}
