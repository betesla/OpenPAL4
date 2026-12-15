#include "effects.h"
#include "core/effects/portable_effect_camera_object.h"
#include "core/effects/render_backend.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_prepare_playback_services.h"
#include "core/combat/system_owner.h"
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
struct ChapterCombatEffects::Impl final {
    portable::ChapterCombatSystemOwner& system;
    std::unique_ptr<portable::IEffectCameraObjectRenderFactory> camera;
    portable::EffectPlayback effects;
    portable::CombatActorManagerIdentity manager;
    portable::CombatPreparePlaybackServices prepare;
    bool closed{};
    Impl(portable::ChapterCombatSystemOwner& system,portable::RenderBackend& backend,
        portable::EffectPlayback::PlanLoader loader,portable::EffectTextures& textures,
        portable::GameplayCrtRandom& random,portable::ParticleCounts& particles,
        portable::EffectObjectCounts& objects,portable::EffectRangeRandom& ranges,
        INativeEffectSound& audio,portable::ICombatPrepareSettings& settings)
        :system(system),effects(std::move(loader),textures,random,particles,objects,&audio,&ranges),
         manager(system,effects),prepare(manager.Token(),effects,random,settings){
        camera=backend.createEffectCameraHosts(effects.GroupToken(),objects.cylinders);
        if(!camera)throw std::logic_error("Combat effect camera host is not provided by the rendering backend");
        effects.BindCameraHosts(*camera);
    }
};
ChapterCombatEffects::ChapterCombatEffects(portable::ChapterCombatSystemOwner& system,portable::RenderBackend& backend,
    portable::EffectPlayback::PlanLoader loader,portable::EffectTextures& textures,portable::GameplayCrtRandom& random,
    portable::ParticleCounts& particles,portable::EffectObjectCounts& objects,portable::EffectRangeRandom& ranges,
    INativeEffectSound& audio,portable::ICombatPrepareSettings& settings)
    :impl_(std::make_unique<Impl>(system,backend,std::move(loader),textures,random,particles,objects,ranges,audio,settings)){}
ChapterCombatEffects::~ChapterCombatEffects(){try{Close();}catch(...){std::terminate();}}
portable::EffectPlayback& ChapterCombatEffects::Playback()noexcept{return impl_->effects;}
portable::CombatActorManagerIdentity& ChapterCombatEffects::Manager()noexcept{return impl_->manager;}
portable::CombatPreparePlaybackServices& ChapterCombatEffects::Prepare()noexcept{return impl_->prepare;}
void ChapterCombatEffects::ApplyCamera(portable::RenderDevice& device){if(impl_->closed)throw std::logic_error("Combat effects retired");impl_->camera->ApplyPendingCameraOverrides(device);}
void ChapterCombatEffects::Close(){auto& p=*impl_;if(p.closed)return;
    if(p.system.Memory().ReadByte(p.manager.Token()+4u))throw std::logic_error("Combat EffectSystem must be disabled before retirement");
    p.prepare.UnbindCompletion();p.manager.Close();p.closed=true;}
}
