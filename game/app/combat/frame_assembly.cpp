#include "frame_assembly.h"
#include "render_hooks.h"
#include "core/combat/graphics_services.h"
#include "core/combat/model_lifecycle.h"
#include "core/combat/render_platform.h"
#include "core/combat/system_owner.h"
#include "core/session/game_session.h"
#include "core/scene/world_frame_context.h"
#include "core/scene/world_frame_runtime.h"

namespace pal4::sdl_game {
struct ChapterCombatFrameAssembly::Impl {
    portable::ChapterWorldFrameRuntime world;
    portable::ChapterWorldFrameContext context;
    portable::ChapterCombatRenderPlatform render;
    std::unique_ptr<portable::ChapterCombatModelLifecycle> models;
    Impl(portable::ChapterHost& host,portable::ChapterCombatSystemOwner& system,portable::RenderBackend& backend,
        portable::CombatCameraProvider& camera,portable::EffectPlayback& effects,ChapterCombatRenderHooksOwner& hooks,
        portable::ICombatSceneUpdateHost& update,portable::ICombatScreenCatalog& catalog,
        std::uint32_t arena,std::uint32_t cameraToken,portable::Matrix& matrix)
        :world(host,arena,cameraToken,matrix),context(arena,world),
         render(backend,camera,system.Frame(),effects,hooks.Hooks(),system.Token(),0u,context,context,update){
        render.FrameRenderer().SetComposite([&catalog]{if(catalog.HasActiveEffect())catalog.CompositeActiveEffect();});
        render.SceneRenderer().BindShadowSettings([&host]{return host.shadow_ground;});
        try{models=std::make_unique<portable::ChapterCombatModelLifecycle>(system,render.SceneRenderer());}
        catch(...){render.SceneRenderer().UnbindShadowSettings();throw;}
    }
    ~Impl(){models.reset();render.SceneRenderer().UnbindShadowSettings();}
};
ChapterCombatFrameAssembly::ChapterCombatFrameAssembly(portable::ChapterHost& host,portable::ChapterCombatSystemOwner& system,
    portable::RenderBackend& backend,portable::CombatCameraProvider& camera,portable::EffectPlayback& effects,
    ChapterCombatRenderHooksOwner& hooks,portable::ICombatSceneUpdateHost& update,portable::ICombatScreenCatalog& catalog,
    std::uint32_t arena,std::uint32_t cameraToken,portable::Matrix& matrix)
    :impl_(std::make_unique<Impl>(host,system,backend,camera,effects,hooks,update,catalog,arena,cameraToken,matrix)){}
ChapterCombatFrameAssembly::~ChapterCombatFrameAssembly()=default;
portable::ChapterCombatRenderPlatform& ChapterCombatFrameAssembly::Render() noexcept{return impl_->render;}
portable::ChapterCombatModelLifecycle& ChapterCombatFrameAssembly::Models() noexcept{return *impl_->models;}
}
