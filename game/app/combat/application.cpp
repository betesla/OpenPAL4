#include "application.h"
#include "battle_audio.h"
#include "input.h"
#include "combat_render_callback_slot.h"
#include "../sdl/ui_input_services.h"
#include "core/scene/application_states.h"
#include "core/combat/prepare_settings.h"
#include "core/combat/configuration_binding.h"
#include "core/combat/scripts.h"
#include "core/combat/render_platform.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "media/audio/openal_combat_listener.h"
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
struct ChapterCombatApplication::Impl final {
    portable::ChapterApplicationStates& application;
    portable::ChapterCombatPrepareSettings settings;
    ChapterCombatAudio audio;
    ChapterCombatEffects effects;
    std::unique_ptr<ChapterSdlUiFrameOwner> owned_ui_frame;
    ChapterUiFrameManager& ui_frame;
    ChapterCombatInput* input{};
    SdlCombatRenderCallbackSlot& slot;
    portable::CombatSceneRender* renderer{};
    portable::CombatCameraProvider* camera{};
    std::unique_ptr<ChapterCombatPlatform> platform;
    bool closed{};
    Impl(portable::ChapterApplicationStates& app,portable::ChapterCombatScripts& scripts,
        portable::ChapterCombatSystemOwner& system,portable::RenderBackend& backend,
        SdlCombatRenderCallbackSlot& slot,SDL_Window* window,NativeScriptEventRouter& router,
        portable::SoundReader reader,std::uint64_t generation,portable::OpenAlDistanceModel model,
        portable::EffectPlayback::PlanLoader loader,portable::EffectTextures& textures,portable::GameplayCrtRandom& random,
        portable::ParticleCounts& particles,portable::EffectObjectCounts& objects,portable::EffectRangeRandom& ranges,
        INativeEffectSound& sound,Media& media,IGlobalKeyDownSpecialRuntime* special,PlatformFactory factory,
        std::function<void()> failure_cleanup,ChapterUiFrameManager* shared_frames)
        :application(app),settings(scripts,app.CombatConfigurationBinding()),audio(std::move(reader),generation,model),
         effects(system,backend,std::move(loader),textures,random,particles,objects,ranges,sound,settings),
         owned_ui_frame(shared_frames ? nullptr : std::make_unique<ChapterSdlUiFrameOwner>(app,media,special)),
         ui_frame(shared_frames ? *shared_frames : owned_ui_frame->Manager()),slot(slot){
        if(!slot.Uses(system,window) || !factory || !app.CombatConfigurationBinding().UsesConfiguration(scripts.Configuration()))
            throw std::invalid_argument("Combat application requires its live script configuration and platform services");
        InputFactory create=[this,&system,&slot,&router](portable::CombatStartOwner& start){
            if(input || !renderer || !camera)throw std::logic_error("Combat application input already created or renderer absent");
            auto result=std::make_unique<ChapterCombatInput>(system,start,*renderer,*camera,slot,
                [this,&slot]{return slot.DispatchPending(*camera).has_value();},router);
            input=result.get();return result;
        };
        try {
        auto dependencies=factory(effects,audio,ui_frame,create);
        renderer=&dependencies.render.SceneRenderer();camera=&dependencies.camera;
        if(&dependencies.application!=&app || &dependencies.system!=&system || &dependencies.router!=&router ||
           !dependencies.ui || dependencies.ui->LegacyFrameManager()!=&ui_frame ||
           &dependencies.combat_effects!=&effects.Playback() || &dependencies.prepare_services!=&effects.Prepare() ||
           &dependencies.listener!=&audio.Listener() || &dependencies.effect_manager!=&effects.Manager() ||
           dependencies.actor_manager_token!=effects.Manager().Token())
            throw std::invalid_argument("Combat application factory returned foreign owners");
        dependencies.create_input=std::move(create);
        platform=std::make_unique<ChapterCombatPlatform>(std::move(dependencies));
        }catch(...){if(failure_cleanup)failure_cleanup();throw;}
    }
};
ChapterCombatApplication::ChapterCombatApplication(portable::ChapterApplicationStates& app,portable::ChapterCombatScripts& scripts,
    portable::ChapterCombatSystemOwner& system,portable::RenderBackend& backend,
    SdlCombatRenderCallbackSlot& slot,SDL_Window* window,NativeScriptEventRouter& router,
    portable::SoundReader reader,std::uint64_t generation,portable::OpenAlDistanceModel model,
    portable::EffectPlayback::PlanLoader loader,portable::EffectTextures& textures,portable::GameplayCrtRandom& random,
    portable::ParticleCounts& particles,portable::EffectObjectCounts& objects,portable::EffectRangeRandom& ranges,
    INativeEffectSound& sound,Media& media,IGlobalKeyDownSpecialRuntime* special,PlatformFactory factory,
    std::function<void()> failure_cleanup,ChapterUiFrameManager* shared_frames)
    :impl_(std::make_unique<Impl>(app,scripts,system,backend,slot,window,router,std::move(reader),generation,model,
        std::move(loader),textures,random,particles,objects,ranges,sound,media,special,std::move(factory),std::move(failure_cleanup),shared_frames)){}
ChapterCombatApplication::~ChapterCombatApplication(){try{Close();}catch(...){std::terminate();}}
ChapterCombatPlatform& ChapterCombatApplication::Platform()noexcept{return *impl_->platform;}
ChapterCombatInput& ChapterCombatApplication::Input(){if(!impl_->input)throw std::logic_error("Combat input is absent");return *impl_->input;}
void ChapterCombatApplication::ObserveEvent(const SDL_Event& event)noexcept{if(impl_->input)impl_->slot.ObserveEvent(event);}
bool ChapterCombatApplication::DispatchPointer(){return impl_->input && impl_->input->DispatchPending();}
void ChapterCombatApplication::PumpAudio(){impl_->audio.Pump();}
void ChapterCombatApplication::PauseAudio(bool paused) noexcept{impl_->audio.Pause(paused);}
void ChapterCombatApplication::SetElapsed(float elapsed){impl_->platform->SetElapsed(elapsed);}
void ChapterCombatApplication::ClosePlatform(){auto& p=*impl_;if(!p.platform)return;p.platform->Close();p.input=nullptr;p.platform.reset();}
void ChapterCombatApplication::Close(){auto& p=*impl_;if(p.closed)return;ClosePlatform();p.effects.Close();p.closed=true;}
}
