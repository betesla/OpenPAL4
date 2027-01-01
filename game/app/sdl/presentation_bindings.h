#pragma once
#include "app/mods/content_provider.h"
#include "app/mods/p0_bridge.h"
#include "core/extensions/presentation/story_clock.h"
#include "core/extensions/actors/render_policy.h"
#include "core/extensions/presentation/playback.h"
#include "core/extensions/presentation/presentation.h"
#include "core/extensions/presentation/view.h"
#include "app/sdl/frame_platform.h"
#include "app/sdl/frame_step_plan.h"
#include "app/sdl/media.h"
#include "ui/game/dialog.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace pal4::sdl_game {
// Player-thread adapter only. Neither SDL event numbers nor native pointers
// cross the package boundary. An absent resource leaves all defaults alone.
class PresentationBindings final {
    using Host=portable::ChapterHost;
    using Context=presentation::Context;
    using Phase=presentation::Phase;
public:
    void Load(){
        const auto source=mods::GetContent("presentation/services");
        auto candidate=source?std::make_unique<presentation::Services>(
            presentation::ReadProfile(source->text,source->package)):nullptr;
        bool accelerated=false;
        if(candidate)if(auto clock=mods::GetContent("combat/clock"))
            accelerated=(clock->text=="accelerated" || clock->text=="accelerated\n");
        service_=std::move(candidate);
        clock_.reset();
        if(service_)clock_.emplace(service_->Settings().clock);
        combatSpeed_=accelerated;
        requested_=recording_=false;
    }
    presentation::Services* Service() const noexcept {return service_.get();}
    void Sync(Host& h,Media* media){
        if(!paceLoaded_ || paceRevision_!=mods::contentRevision){
            const auto dialogue=mods::GetContent("presentation/dialogue-clock");
            const auto story=mods::GetContent("presentation/story-clock");
            const auto textClock=dialogue?presentation::ReadStoryClock("presentation/dialogue-clock",dialogue->text):presentation::StoryClock{};
            presentation::DialogueGate gate;
            if(dialogue && !textClock.enabledSetting.empty()){
                gate={dialogue->package,textClock.enabledAction,mods::contentRevision,
                      mods::ReadDialogueSwitch(*dialogue,textClock.enabledSetting)};
            }
            const auto configured=dialogue?textClock.percent:0u;
            const auto text=gate.effective(configured);
            auto candidate=story?presentation::ReadStoryClock("presentation/story-clock",story->text):presentation::StoryClock{};
            if(dialogue || story || textPercent_ || !pace_.settings().key.empty())
                h.trace<<"presentation clocks text="<<(text?text:100)<<" story="<<candidate.steps
                       <<" hold="<<candidate.holdMs<<" key="<<candidate.key<<" panel="<<candidate.panel<<std::endl;
            presentation::dialogueGate=std::move(gate);
            configuredText_=configured;
            pace_.configure(std::move(candidate));
            paceRevision_=mods::contentRevision;
            paceLoaded_=true;
        }
        const auto rate=configuredText_?presentation::dialogueGate.effective(configuredText_):0u;
        if(rate!=textPercent_){
            restoreText_|=textPercent_ && !rate;
            textPercent_=rate;
            if(configuredText_)h.trace<<"presentation dialogue enabled="<<(rate!=0)
                                     <<" percent="<<rate<<std::endl;
        }
        if(h.dialog && (textPercent_ || restoreText_ || service_)){
            h.dialog->SetTextRate(textPercent_?textPercent_/100.f:service_?service_->TextRate():1.f);
            restoreText_=false;
        }
        if(traceTiming_ && h.dialog && h.dialog->Visible()){
            const auto page=h.dialog->PageStatus();
            if(page.id && (!lastPage_ || page.id!=lastPage_->id || page.generation!=lastPage_->generation ||
                          page.page!=lastPage_->page || page.finished!=lastPage_->finished)){
                const auto observedRate=textPercent_?textPercent_:service_?unsigned(std::lround(service_->TextRate()*100)):100u;
                h.trace<<"presentation page id="<<page.id<<" page="<<page.page<<" length="<<page.length
                       <<" finished="<<page.finished<<" text="<<observedRate<<" voice="<<page.voice
                       <<" ms="<<SDL_GetTicks()<<std::endl;
                lastPage_=page;
            }
        }else if(lastPage_)lastPage_.reset();
        if(!service_)return;
        if(h.sound_services)h.sound_services->SetDialogueGain(service_->DialogueGain());
        if(!media){movieCursor_=0;playback_={};return;}
        const auto& events=media->MovieEvents();
        if(events.size()<movieCursor_){movieCursor_=0;playback_={};}
        while(movieCursor_<events.size()){
            const auto& e=events[movieCursor_++];
            using Kind=MovieEventKind;
            using End=presentation::End;
            if(e.kind==Kind::requested){playback_.Begin(e.generation,e.operation);continue;}
            if(e.kind==Kind::started){playback_.Started(e.generation,e.operation);continue;}
            const auto end=e.kind==Kind::completed?End::completed:e.kind==Kind::skipped?End::skipped:
                e.kind==Kind::failed?End::failed:End::cancelled;
            if(const auto receipt=playback_.Finish(e.generation,e.operation,end,e.detail)){
                h.trace<<"presentation movie generation="<<receipt->generation<<" operation="<<receipt->operation
                       <<" terminal="<<static_cast<int>(receipt->end)<<std::endl;
                if(movieFinished)movieFinished(*receipt);
            }
        }
    }
    bool PaceEvent(SDL_Event& e,std::uint64_t ms,bool available){
        if(e.type==SDL_APP_WILLENTERBACKGROUND || e.type==SDL_APP_DIDENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST))pace_.focus(false);
        if(e.type==SDL_APP_DIDENTERFOREGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED))pace_.focus(true);
        if((e.type!=SDL_KEYDOWN && e.type!=SDL_KEYUP) || pace_.settings().key.empty())return false;
        const bool down=e.type==SDL_KEYDOWN;
        if(down && (e.key.keysym.mod & (KMOD_CTRL|KMOD_SHIFT|KMOD_ALT|KMOD_GUI)))return false;
        using Route=presentation::StoryGesture::Route;
        auto route=pace_.key(SDL_GetKeyName(e.key.keysym.sym),down,e.key.repeat!=0,ms,available);
        if(route==Route::tap){
            // The original down edge was reserved for a hold. Send a tap
            // through the normal routing chain, including the matching up.
            SDL_Event release=e;
            if(SDL_PushEvent(&release)!=1)return true;
            e.type=SDL_KEYDOWN;e.key.state=SDL_PRESSED;e.key.repeat=0;
        }
        return route==Route::consume;
    }
    bool PaceTick(Host& h,std::uint64_t ms,bool available,bool nativeConfirm=false){
        if(service_ && (service_->Paused() || service_->Blurred()))available=false;
        const bool visible=h.dialog && h.dialog->Visible();
        auto confirm=pace_.tick(ms,available,!nativeConfirm && visible);
        if(traceTiming_ && lastPlan_!=reportedPlan_){
            reportedPlan_=lastPlan_;
            h.trace<<"presentation story planned="<<reportedPlan_<<std::endl;
        }
        if(held_!=pace_.fast()){
            held_=pace_.fast();
            h.trace<<"presentation story hold="<<held_<<" steps="<<(held_?pace_.settings().steps:1u)<<std::endl;
        }
        return confirm;
    }
    void PacePlan(FrameStepPlan& plan,bool available,bool nativeFast,bool panel=false){
        const auto rate=pace_.multiplier(available,nativeFast,panel);
        paceAccelerated_=false;
        lastPlan_=1;
        if(!plan.count || (service_ && (service_->Paused() || service_->Blurred())))return;
        if(nativeFast && panel && available && pace_.settings().panel){
            plan.count=rate;
            paceAccelerated_=rate>1;
        }else if(!nativeFast && rate>1){
            // Preserve the normal simulation slice even below 20 fps.
            // Neither wall clock nor decoder/device timestamps are scaled.
            plan.count=std::min(30u,plan.count*rate);
            paceAccelerated_=true;
        }
        if(paceAccelerated_)lastPlan_=rate;
    }
    bool PaceAccelerated()const noexcept{return paceAccelerated_;}
    bool Event(const SDL_Event& e,Host& h,Media* media,std::uint64_t ms,bool& capture,bool& fast){
        if(!service_)return false;
        if(e.type==SDL_WINDOWEVENT && (e.window.event==SDL_WINDOWEVENT_FOCUS_LOST ||
                                      e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)){
            const bool focus=e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED;
            Apply(service_->Focus(focus),h,media,fast);
            if(media && service_->Settings().pauseOnBlur)media->Pause(!focus || service_->Paused());
            Sync(h,media);
            return false; // native IME, pointer and gamepad owners also receive cancellation
        }
        if(e.type==SDL_CONTROLLERDEVICEREMOVED){Apply(service_->Cancel(),h,media,fast);return false;}
        std::string key;
        bool down=false,repeat=false;
        if(e.type==SDL_KEYDOWN || e.type==SDL_KEYUP){
            down=e.type==SDL_KEYDOWN;
            // Never steal the game's Ctrl+F10 diagnostic toggle.
            if(down && (e.key.keysym.mod & (KMOD_CTRL|KMOD_SHIFT|KMOD_ALT|KMOD_GUI)))return false;
            key=SDL_GetKeyName(e.key.keysym.sym);
            repeat=e.key.repeat!=0;
        }else if(e.type==SDL_CONTROLLERBUTTONDOWN || e.type==SDL_CONTROLLERBUTTONUP){
            down=e.type==SDL_CONTROLLERBUTTONDOWN;
            if(e.cbutton.button==SDL_CONTROLLER_BUTTON_Y)key="Pad.Y";
        }else if(e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP){
            down=e.type==SDL_MOUSEBUTTONDOWN;
            if(e.button.button==SDL_BUTTON_LEFT)key="Mouse.Left";
            if(e.button.button==SDL_BUTTON_RIGHT)key="Mouse.Right";
        }
        if(key.empty())return false;
        const auto routed=service_->Input(Current(h,media),key,down,ms,repeat);
        Apply(routed,h,media,fast);
        capture|=requested_;
        return routed.consumed;
    }
    void Tick(Host& h,Media* media,std::uint64_t ms,bool& capture,bool& fast){
        const auto context=Current(h,media);
        actors::SetRenderContext(context==Context::combat?"combat":context==Context::scene?"scene":context==Context::story?"story":context==Context::dialogue?"dialogue":"other");
        if(!service_)return;
        ++frame_;
        Apply(service_->Tick(context,ms),h,media,fast);
        service_->Camera(context,h.camera_yaw_input,h.camera_pitch_input,h.camera_distance_steps);
        requested_|=recording_;
        capture|=requested_;
    }
    void Adjust(Host& h,FrameStepPlan& plan){
        if(!service_)return;
        const auto state=h.application_states?h.application_states->CurrentStateId().value_or(0):0u;
        if(state!=1 && state!=3)return;
        if(service_->Paused() || service_->Blurred()){
            const auto dt=service_->Advance(0);
            plan={dt.simulation>0?1u:0u,static_cast<float>(dt.simulation)};
        }else if(state==3 && combatSpeed_){
            const auto scaled=static_cast<float>(plan.count)*service_->Settings().combatRate;
            const auto count=std::clamp(static_cast<unsigned>(std::ceil(scaled)),1u,30u);
            plan={count,plan.seconds*(scaled/count)};
        }
    }
    // True means this adapter handled a package capture. The caller should
    // keep native test and diagnostic captures independent.
    bool Capture(const FramePlatform& presenter,const std::filesystem::path& root){
        if(!service_ || !requested_)return false;
        requested_=false;
        try{
            if(!recorder_)recorder_=std::make_unique<presentation::FrameRecorder>(root);
            const bool hud=service_->Settings().includeHud;
            const auto bytes=hud?presenter.CaptureRgba():presenter.LatestSceneRgba();
            const auto file=recorder_->Write(frame_,{presenter.RenderWidth(),presenter.RenderHeight(),bytes,hud});
            if(exported)exported(file);
        }catch(const std::exception& e){
            recording_=false;
            std::cerr<<"presentation export failed: "<<e.what()<<'\n';
        }
        return true;
    }

    std::function<void(const presentation::MovieReceipt&)> movieFinished;
    std::function<void(const presentation::Action&)> action;
    std::function<void(const std::filesystem::path&)> exported;
private:
    const bool traceTiming_=std::getenv("PAL4_TRACE_PRESENTATION")!=nullptr;
    std::optional<portable::DialogPageStatus> lastPage_;
    unsigned lastPlan_{1},reportedPlan_{1};
    presentation::StoryGesture pace_;
    std::uint64_t paceRevision_{};
    unsigned textPercent_{},configuredText_{};
    bool paceLoaded_{},restoreText_{},paceAccelerated_{},held_{};
    std::unique_ptr<presentation::Services> service_;
    std::optional<presentation::ClockLease> clock_;
    std::unique_ptr<presentation::FrameRecorder> recorder_;
    presentation::Playback playback_;
    std::size_t movieCursor_{};
    bool previousFast_{},recording_{},requested_{},combatSpeed_{};
    std::uint64_t frame_{};
    static Context Current(Host& h,Media* media){
        if(media && media->PlayingMovie())return Context::movie;
        if(h.dialog && h.dialog->Visible())return Context::dialogue;
        const auto state=h.application_states?h.application_states->CurrentStateId().value_or(0):0u;
        if(state==3)return Context::combat;
        if(state!=1)return Context::menu;
        if(h.game && (h.game->State()==portable::ScriptState::prepared || h.game->State()==portable::ScriptState::suspended))
            return Context::story;
        return Context::scene;
    }
    void Apply(const presentation::Dispatch& dispatch,Host& h,Media* media,bool& fast){
        for(const auto& conflict:dispatch.conflicts)
            h.trace<<"presentation binding conflict key="<<conflict.control<<" owner="<<conflict.owner
                   <<" action="<<conflict.action<<std::endl;
        for(const auto& item:dispatch.actions){
            if(action)action(item);
            if(item.action=="fast"){
                if(item.phase==Phase::begin){previousFast_=fast;fast=true;}
                if(item.phase==Phase::cancel || item.phase==Phase::end)fast=previousFast_;
            }
            if(item.phase!=Phase::trigger)continue;
            if(item.action=="capture")requested_=true;
            else if(item.action=="record")recording_=!recording_;
            else if(item.action=="combatSpeed")combatSpeed_=!combatSpeed_;
            else if(item.action=="pause"){
                service_->Pause(!service_->Paused());
                if(media)media->Pause(service_->Blurred() || service_->Paused());
            }else if(item.action=="step")service_->Step();
            else if(item.action=="skipMovie" && media && media->PlayingMovie()){
                if(!media->SkipMovie("escape"))throw std::logic_error("active movie could not be skipped");
            }
            else if(item.action=="confirm" && h.dialog && h.dialog->Visible()){
                const auto page=h.dialog->PageStatus();
                h.dialog->Confirm(page.generation,page.id);
            }
            h.trace<<"presentation action="<<item.action<<" owner="<<item.owner<<std::endl;
        }
    }
};
} // namespace pal4::sdl_game
