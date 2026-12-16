#pragma once
#include "core/characters/actor_renderer.h"
#include "core/effects/render_device.h"
#include "core/scene/scene_renderer.h"
#include "core/effects/effect_renderer.h"
#include "core/effects/portable_shadow_camera.h"
#include "core/scene/scene_world_renderer.h"
#include "core/effects/render_frame_runtime_state.h"
#include "core/effects/portable_effect_camera_object.h"
#include <memory>
#include <string_view>

namespace pal4::portable {
class ActorShadowMask;
// Game-facing owner/factory. Native device setup is supplied at platform
// composition; no native window, RenderWare, GL or SDK object enters this API.
class RenderBackend {
public:
    virtual ~RenderBackend() = default;
    virtual RenderDevice& device() = 0;
    // Use when immediate transparent world draws need sky color already in
    // the target. Legacy backends retain the original deferred sky order.
    virtual bool needsSkyBackdropBeforeWorld() const noexcept { return false; }
    virtual bool defersWorldAlphaUntilOpaque() const noexcept { return false; }
    virtual SceneCulling environmentLayerCulling(std::string_view,std::string_view,std::string_view) const noexcept {
        return SceneCulling::clockwise;
    }
    virtual std::unique_ptr<RenderTexture> createRenderTexture(const RenderTextureOptions&,std::string& error) = 0;
    virtual std::unique_ptr<SceneRenderer> createScene() = 0;
    // Null only for backends without an original BSP/world implementation.
    virtual std::unique_ptr<SceneWorldRenderer> createSceneWorld(
        SceneRenderer&,std::span<SceneRenderer* const>,WorldRenderOrder=WorldRenderOrder::back_to_front) {return {};}
    virtual std::unique_ptr<ActorRenderer> createActor() = 0;
    virtual std::unique_ptr<EffectRenderer> createEffect() = 0;
    // Clumps are submitted immediately inside the effect pass. Backends
    // with distinct Atomic and effect pipelines must apply effect states.
    virtual void drawEffectClump(ActorRenderer& actor) { actor.Render(); }
    virtual std::unique_ptr<IEffectCameraObjectRenderFactory> createEffectCameraHosts(std::uint32_t, std::uint32_t&) { return {}; }
    virtual std::unique_ptr<ShadowCamera> createShadowCamera() = 0;
    // Complete resource set on an idle current device. Reject uncoordinated
    // owners, including clean roots, rather than silently saving a subset.
    virtual RenderFrameRuntimeState CaptureFrameRuntimeState(
        std::span<SceneRenderer* const>,std::span<ActorRenderer* const>)const {
        throw std::logic_error("render backend: global Frame checkpoint unavailable");
    }
    virtual void RestoreFrameRuntimeState(const RenderFrameRuntimeState&,
        std::span<SceneRenderer* const>,std::span<ActorRenderer* const>) {
        throw std::logic_error("render backend: global Frame restoration unavailable");
    }
    virtual RenderFrameRuntimeState CaptureFrameRuntimeStateWithShadows(
        std::span<SceneRenderer* const>,std::span<ActorRenderer* const>,std::span<const ActorShadowMask* const>)const {
        throw std::logic_error("render backend: coordinated shadow Frame checkpoint unavailable");
    }
    virtual void RestoreFrameRuntimeStateWithShadows(const RenderFrameRuntimeState&,
        std::span<SceneRenderer* const>,std::span<ActorRenderer* const>,std::span<const ActorShadowMask* const>) {
        throw std::logic_error("render backend: coordinated shadow Frame restoration unavailable");
    }
};
}
