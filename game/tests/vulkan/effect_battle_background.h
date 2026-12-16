#pragma once

#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include "core/scene/arena_source.h"
#include <filesystem>
#include <stdexcept>

namespace pal4::test {

// M01 has a static retail BSP and no separate environment DFFs. Use the
// active VK camera and the game's world pass; never read reference pixels
// or reference camera poses into the renderer.
class EffectBattleBackground final {
public:
    EffectBattleBackground(portable::RenderBackend& backend, const std::filesystem::path& data)
        : backend_(backend) {
        portable::ArenaSource source(data);
        world_ = source.ReadOriginalWorld("CombatWorld", "M01");
        renderer_ = backend_.createScene();
        if (!renderer_) throw std::runtime_error("missing scene renderer");
        renderer_->Build(world_);
        binding_ = backend_.createSceneWorld(*renderer_, {}, portable::WorldRenderOrder::back_to_front);
        if (!binding_) throw std::runtime_error("missing battle scene binding");
        std::string error;
        if (!backend_.device().setAmbientLight({1,1,1,1},error)) throw std::runtime_error(error);
    }
    void Synchronize() { binding_->Synchronize(); }
    void Draw() {
        portable::SceneRenderQueue queue;
        portable::SceneRenderOptions options;
        options.culling = portable::SceneCulling::clockwise;
        options.alpha_cutoff = 0;
        if (backend_.defersWorldAlphaUntilOpaque()) {
            options.alpha_queue = &queue;
            options.world_alpha_sort_eye = backend_.device().observedCamera().value().eye;
        }
        binding_->Render({},options,{});
        queue.Flush();
    }
private:
    portable::RenderBackend& backend_;
    portable::Scene world_;
    std::unique_ptr<portable::SceneRenderer> renderer_;
    std::unique_ptr<portable::SceneWorldRenderer> binding_;
};

}  // namespace pal4::test
