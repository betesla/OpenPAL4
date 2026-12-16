#include "render_hooks.h"
#include "effects.h"
#include "platform.h"
#include "input.h"
#include "live_battle.h"
#include "combat_host_services.h"
#include "combat_system_end.h"
#include "core/combat/combat_system_ui.h"
#include "core/combat/battle_session.h"
#include "core/base/random_number_generator.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/timed_events.h"
#include "core/combat/quick_end.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/combat_camera_provider.h"
#include "core/effects/effect_group_renderer.h"
#include "core/effects/render_backend.h"
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace {
template<class T>T& Required(T* value,const char* message){if(!value)throw std::logic_error(message);return *value;}
}
struct ChapterCombatRenderHooksOwner::Impl {
    portable::ChapterCombatSystemOwner& system;portable::RenderBackend& backend;
    portable::CombatCameraProvider& camera;ChapterCombatEffects& effects;
    portable::EffectGroupRenderer& geometry;CombatRenderUiServices ui;RandomNumberGenerator& random;NativeScriptEventRouter& router;
    ChapterCombatPlatform* platform{};ChapterCombatInput* input{};ChapterCombatSystemEnd* end{};
    portable::ChapterCombatQuickEnd* quick{};float elapsed{};
    // CameraObject can replace the base combat pose before rendering.
    // Keep its basis for the next billboard update, not a UI/preview camera.
    std::optional<portable::RenderCamera> effect_camera;
    auto& Platform(){return Required(platform,"Combat frame has no bound platform");}
    auto& Battle(){return Required(Platform().LiveBattle(),"Combat frame has no live staged battle");}
    auto& Quick(){return Required(quick,"Combat quick-end owner is not bound");}
    Impl(portable::ChapterCombatSystemOwner& s,portable::RenderBackend& b,portable::CombatCameraProvider& c,
        ChapterCombatEffects& e,portable::EffectGroupRenderer& g,CombatRenderUiServices services,
        RandomNumberGenerator& r,NativeScriptEventRouter& events)
        :system(s),backend(b),camera(c),effects(e),geometry(g),ui(std::move(services)),random(r),router(events){
        if(!ui.renderUi || !ui.externalConsoleQueueBound || !ui.renderConsole)
            throw std::invalid_argument("Combat frame requires live UI and console services");
        geometry.BindPlayback(effects.Playback());
    }
    void Frame(std::uint32_t frame){if(!frame)throw std::invalid_argument("Combat phase requires an actual frame token");}
    void System(std::uint32_t token){if(token!=system.Token())throw std::invalid_argument("foreign Combat frame System");}
};
ChapterCombatRenderHooksOwner::ChapterCombatRenderHooksOwner(portable::ChapterCombatSystemOwner& s,
    portable::RenderBackend& b,portable::CombatCameraProvider& c,ChapterCombatEffects& e,
    portable::EffectGroupRenderer& g,CombatRenderUiServices ui,
    RandomNumberGenerator& r,NativeScriptEventRouter& events):impl_(std::make_unique<Impl>(s,b,c,e,g,std::move(ui),r,events)){}
ChapterCombatRenderHooksOwner::~ChapterCombatRenderHooksOwner()=default;
portable::ChapterCombatRenderHooks ChapterCombatRenderHooksOwner::Hooks(){
    auto& p=*impl_;portable::ChapterCombatRenderHooks h;
    h.elapsed=[&p]{return p.elapsed;};
    h.apply_camera_effect=[&p](auto& device){
        const auto base = device.observedCamera();
        p.effects.ApplyCamera(device);
        const auto applied = device.observedCamera();
        p.effect_camera = applied != base ? applied : std::nullopt;
    };
    h.render_game_objects=[&p](auto frame){
        p.Frame(frame);auto active=p.camera.Activate();
        const auto info=p.backend.device().info();
        if(info.width<=0 || info.height<=0)throw std::logic_error(
            "Combat geometry target dimensions are invalid: width="+std::to_string(info.width)+
            " height="+std::to_string(info.height)+" frames_begun="+std::to_string(info.framesBegun)+
            " frames_presented="+std::to_string(info.framesPresented)+" driver="+info.videoDriver+
            " device="+std::to_string(reinterpret_cast<std::uintptr_t>(&p.backend.device())));
        const float aspect=float(info.width)/float(info.height);
        const auto pose = p.effect_camera.value_or(p.camera.RenderPose(aspect));
        p.geometry.PrepareFromCamera(p.effects.Playback(),pose);
        (void)p.geometry.Draw();
    };
    h.render_ui=[&p](auto frame){p.Frame(frame);p.ui.renderUi();};
    h.render_console=[&p](auto frame){
        p.Frame(frame);
        if(!p.ui.externalConsoleQueueBound())(void)p.Platform().ConsoleAnimations().Dispatch(frame);
        p.ui.renderConsole();
    };
    h.render_debug=[&p](auto frame){
        p.Frame(frame);
        if(p.system.ReadByte(p.system.Token()+518u))throw std::logic_error("original Combat debug-text drawing is not bound");
    };
    h.sync_effect_attachments=[&p]{p.Battle().SyncAttachments();};
    h.frame_scale=[&p]{auto* live=p.Platform().LiveBattle();return live ? live->Battle().FrameScale() : 1.f;};
    h.update_timed_events=[&p](float dt){p.Platform().TimedEvents().Update(dt);};
    h.update_actor_data=[&p](float dt){p.Battle().AdvanceActors(dt);};
    h.dispatch_system_update=[&p](float dt){(void)p.Platform().Start().ManagerEvents().DispatchFrame(dt);};
    h.update_console_animation=[&p](float dt){p.Platform().ConsoleAnimations().Update(dt);};
    h.update_world_and_input=[&p](float dt){
        auto active=p.camera.Activate();
        auto& input=Required(p.input,"Combat input owner is not bound");
        p.Platform().SceneRenderer().UpdateWorldParameters(dt);
        (void)input.DispatchPending();
    };
    h.update_game_objects=[&p](float elapsed){
        auto active=p.camera.Activate();const auto info=p.backend.device().info();
        if(info.width<=0 || info.height<=0)throw std::logic_error("Combat effect camera target dimensions are invalid");
        p.effects.Playback().SetSceneCamera(p.effect_camera.value_or(
            p.camera.RenderPose(float(info.width)/float(info.height))));
        p.effects.Playback().Advance(elapsed);
    };
    h.close_combat_ui=[&p](auto token){p.System(token);(void)CombatSystemUi::Close(token,p.ui.systemUi);};
    h.end_combat=[&p](auto token){p.System(token);Required(p.end,"Combat End owner is not bound").Run(token);};
    h.random_number=[&p]{return p.random.Next();};
    h.create_quick_end_iterator=[&p](auto bucket){return p.Quick().CreateCandidate(bucket);};
    h.candidate_count=[&p](auto iterator){return p.Quick().CandidateCount(iterator);};
    h.candidate_actor=[&p](auto iterator){return p.Quick().CandidateActor(iterator);};
    h.run_candidate_action=[&p](auto actor){p.Quick().RunCandidate(actor);};
    h.release_candidate=[&p](auto iterator,auto flag){p.Quick().ReleaseCandidate(iterator,flag);};
    h.dispatch_script_event=[&p](auto name,std::uint32_t payload){
        if(name!="quick_end" && name!="close_system")throw std::invalid_argument("unexpected Combat frame event");
        const auto token=p.system.Memory().MapBorrowedBytes(std::as_writable_bytes(std::span(&payload,1)));
        struct Release{portable::ObjectMemory& memory;std::uint32_t token;~Release(){memory.UnmapBorrowed(token);}} release{p.system.Memory(),token};
        (void)p.router.Dispatch(name,token);
    };
    portable::ValidateChapterCombatRenderHooks(h);return h;
}
void ChapterCombatRenderHooksOwner::SetElapsed(float elapsed){
    if(!std::isfinite(elapsed)||elapsed<0.f)throw std::invalid_argument("Combat frame elapsed is invalid");
    impl_->elapsed=elapsed;
}
void ChapterCombatRenderHooksOwner::BindPlatform(ChapterCombatPlatform& value){if(impl_->platform)throw std::logic_error("Combat frame platform already bound");impl_->platform=&value;}
void ChapterCombatRenderHooksOwner::BindInput(ChapterCombatInput& value){if(impl_->input)throw std::logic_error("Combat frame input already bound");impl_->input=&value;}
void ChapterCombatRenderHooksOwner::BindEnd(ChapterCombatSystemEnd& value){if(impl_->end)throw std::logic_error("Combat frame End already bound");impl_->end=&value;}
void ChapterCombatRenderHooksOwner::UnbindEnd(ChapterCombatSystemEnd& value){if(impl_->end!=&value)throw std::logic_error("foreign Combat frame End");impl_->end=nullptr;}
void ChapterCombatRenderHooksOwner::BindQuickEnd(portable::ChapterCombatQuickEnd& value){if(impl_->quick)throw std::logic_error("Combat frame quick-end already bound");impl_->quick=&value;}
void ChapterCombatRenderHooksOwner::UnbindQuickEnd(portable::ChapterCombatQuickEnd& value){if(impl_->quick!=&value)throw std::logic_error("foreign Combat frame quick-end");impl_->quick=nullptr;}
void ChapterCombatRenderHooksOwner::ReleaseBattle(){impl_->input=nullptr;impl_->end=nullptr;impl_->quick=nullptr;}
}
