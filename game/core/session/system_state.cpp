#include "core/session/system_state.h"

#include "core/session/game_session.h"
#include "core/scripting/script_system_ui_adapter.h"
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::uint32_t scene_state=1,system_state=2,system_event=0x8a80b8;
constexpr std::size_t scene_color_bytes=800u*600u*4u;

ChapterStateRegistry& SystemRegistry(ChapterHost& host) {
    if(!host.application_states || !host.game_services)
        throw std::logic_error("System state requires an initialized chapter session");
    return host.application_states->CombatComposition().States();
}
}

struct ChapterSystemStateOwner::Impl final : IChapterState, IScriptSystemUiOwner,
                                             std::enable_shared_from_this<Impl> {
    ChapterHost& host;
    ChapterApplicationStates* application;
    GameServices* services;
    ChapterStateRegistry& registry;
    std::unique_ptr<IChapterSystemPresentation> presentation;
    CaptureRgba capture;
    ScriptSystemUiAdapter script{*this};
    std::function<void(std::int32_t)> previous_open_system;
    ChapterClock::time_point paused_at;
    float elapsed{};
    bool entered{},close_requested{},closed{};

    Impl(ChapterHost& owner,std::unique_ptr<IChapterSystemPresentation> display,CaptureRgba capture)
        :host(owner),application(owner.application_states.get()),services(owner.game_services.get()),
         registry(SystemRegistry(owner)),presentation(std::move(display)),capture(std::move(capture)) {
        if(!presentation || !this->capture)
            throw std::invalid_argument("System state requires presentation and live scene capture providers");
    }

    void Register() {
        std::function<void(std::int32_t)> open=[weak=weak_from_this()](std::int32_t index){
            const auto self=weak.lock();
            if(!self || self->closed)throw std::logic_error("System script owner retired");
            self->Open(index);
        };
        (void)registry.Register(shared_from_this());
        previous_open_system.swap(services->open_system_ui);
        services->open_system_ui.swap(open);
    }

    bool Active() const noexcept {
        return !closed && entered && host.application_states.get()==application;
    }

    void ResetInput() {
        host.movement_input_gate.Arm(host.input_x,host.input_y);
        host.input_x=host.input_y=0;
        host.camera_yaw_input=host.camera_pitch_input=0;
        host.direction_input.Reset();
        host.confirm_pending=false;
        host.confirm_suppressed=host.input_confirm;
        host.free_control_active=false;
    }

    std::uint32_t Id() const noexcept override {return system_state;}
    bool Enter(std::uint32_t previous,std::uint32_t argument) override {
        if(closed || entered || previous!=scene_state || argument || host.scene_ui.game_state!=scene_state)
            throw std::logic_error("invalid System state entry");
        try {
            const auto pixels=capture();
            if(pixels.size()!=scene_color_bytes)
                throw std::runtime_error("System state requires the previous 800x600 RGBA scene capture");
            EnsureChapterInventory(host);
            host.console.SetVisibilityWord(0);
            host.scene_ui.OnWorldActorEvent(false);
            host.scene_ui.HideInteraction();
            host.scene_ui.game_state=system_state;
            presentation->Open(pixels);
            ResetInput();
            paused_at=ChapterClock::now();
            elapsed=0;
            close_requested=false;
            entered=true;
            return true;
        } catch (...) {
            presentation->Close();
            host.scene_ui.game_state=scene_state;
            if(host.controller.State().enabled)host.scene_ui.OnWorldActorEvent(true);
            ResetInput();
            throw;
        }
    }

    void Leave(std::uint32_t next) override {
        if(!entered)return;
        presentation->Close();
        host.animation_start+=ChapterClock::now()-paused_at;
        host.scene_ui.game_state=scene_state;
        if(next==scene_state && host.controller.State().enabled)host.scene_ui.OnWorldActorEvent(true);
        ResetInput();
        entered=false;
        close_requested=false;
    }
    std::uint32_t Update(float step) override {
        if(!Active())throw std::logic_error("System update requires its active state");
        elapsed=step;
        if((close_requested || presentation->Update(step)) && !registry.Transition(scene_state,0))
            throw std::runtime_error("Scene rejected System return");
        return 1;
    }
    void Render(std::uint32_t) override {
        if(!Active())throw std::logic_error("System render requires its active state");
        presentation->Render(elapsed);
    }
    bool NeedsLeave() const noexcept override {return entered;}
    bool CanRetire() const noexcept override {return !entered;}

    void Open(std::int32_t index) {
        if(index<0 || index>6)return;
        if(!presentation->CanOpenPage(static_cast<std::uint32_t>(index)+1))
            throw std::logic_error("requested System page has no game presentation");
        script.Open(index);
    }
    void EnterSystem(std::uint32_t state,std::uint32_t flags) override {
        if(state!=system_state || flags || !registry.Transition(state,flags))
            throw std::runtime_error("System script transition failed");
    }
    void DispatchSystemEvent(std::uint32_t descriptor,std::uint32_t selector,std::uint32_t reserved) override {
        if(descriptor!=system_event || reserved || !Active())
            throw std::logic_error("invalid System frame event");
        presentation->SelectPage(selector);
    }

    void Close() {
        if(closed)return;
        if(host.application_states.get()!=application || host.game_services.get()!=services)
            throw std::logic_error("System state must close before StopGame");
        if(registry.CurrentStateId()==system_state) {
            if(registry.Faulted())registry.LeaveFaulted(scene_state);
            else if(!registry.Transition(scene_state,0))throw std::runtime_error("Scene rejected System shutdown");
        }
        services->open_system_ui=std::move(previous_open_system);
        presentation.reset();
        capture={};
        closed=true;
    }
};

ChapterSystemStateOwner::ChapterSystemStateOwner(ChapterHost& host,
    std::unique_ptr<IChapterSystemPresentation> presentation,CaptureRgba capture)
    :impl_(std::make_shared<Impl>(host,std::move(presentation),std::move(capture))) {
    impl_->Register();
}
ChapterSystemStateOwner::~ChapterSystemStateOwner() {
    try {Close();} catch (...) {std::terminate();}
}
bool ChapterSystemStateOwner::OpenFromHud() {
    if(impl_->closed || !impl_->host.scene_ui.hud_visible ||
       impl_->registry.CurrentStateId()!=scene_state)return false;
    impl_->Open(0);
    return impl_->Active();
}
bool ChapterSystemStateOwner::Active() const noexcept {return impl_->Active();}
void ChapterSystemStateOwner::RequestClose() noexcept {if(Active())impl_->close_requested=true;}
void ChapterSystemStateOwner::Close() {impl_->Close();}
}
