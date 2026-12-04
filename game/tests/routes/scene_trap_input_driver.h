#pragma once
#include "core/session/game_session.h"
#include <SDL.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
class SceneTrapInputDriver final {
    SDL_Window* window_;std::ostream& log_;std::ofstream receipt_;
    unsigned phase_{},actions_{},capture_{};std::uint64_t deadline_{},fifth_at_{};std::size_t baseline_{};
    static void Check(bool value,const char* what){if(!value)throw std::runtime_error(what);}
    void Key(){SDL_Event event{};event.type=SDL_KEYDOWN;event.key.windowID=SDL_GetWindowID(window_);event.key.state=SDL_PRESSED;event.key.keysym.sym=SDLK_c;event.key.keysym.scancode=SDL_SCANCODE_C;
        Check(SDL_PushEvent(&event)==1,"trap test SDL keydown rejected");event.type=SDL_KEYUP;event.key.state=SDL_RELEASED;Check(SDL_PushEvent(&event)==1,"trap test SDL keyup rejected");}
    static std::size_t Records(portable::ChapterHost& h){
        std::size_t count{};(void)h.arena_skill_state->VisitObjects([&](auto& state,std::uint32_t record){
            const auto actor=h.arena_skill_state->ActorForRecord(record);
            Check(state.kind==0u && state.active && actor && h.scene_renderer->HasDynamicWorldActor(*actor),"trap record does not own an active world actor");++count;return 1u;
        });return count;
    }
    void Write(portable::ChapterHost& h,const char* event,std::size_t records){
        std::ostringstream sound;if(h.sound_services)h.sound_services->WriteReport(sound);
        const auto& hint=h.interaction_hints->View();
        receipt_<<"{\"event\":"<<std::quoted(event)<<",\"actions\":"<<actions_
                <<",\"rage\":"<<h.players.Slots()[0].progress.rage<<",\"trap_records\":"<<records
                <<",\"world_actors\":"<<h.scene_renderer->DynamicWorldActorCount()
                <<",\"hint_visible\":"<<(hint.visible?"true":"false")<<",\"hint\":"<<std::quoted(hint.text)
                <<",\"sound_report\":"<<(sound.str().empty()?"null":sound.str())<<"}\n"<<std::flush;
        Check(bool(receipt_),"trap test receipt write failed");
    }
public:
    SceneTrapInputDriver(SDL_Window* window,std::ostream& log,const std::string& directory)
        :window_(window),log_(log),receipt_(directory+"/scene-trap-input.jsonl",std::ios::trunc){Check(window_&&bool(receipt_),"trap test owner unavailable");}
    bool Done()const noexcept{return phase_==4u;}
    unsigned TakeCapture()noexcept{return std::exchange(capture_,0u);}
    void Tick(bool ready,portable::ChapterHost& h){
        if(Done())return;const auto now=SDL_GetTicks64();
        if(!phase_){
            if(!ready)return;
            Check(h.players.Leader()==0u && h.players.Slots()[0].role.Number("ROLE_ID")==1001u && h.players.Slots()[0].progress.rage==60,"trap test requires the real Tianhe rage-60 fixture");
            Check(Records(h)==0u,"trap test requires no existing traps");baseline_=h.scene_renderer->DynamicWorldActorCount();
            Write(h,"before",0);Key();phase_=1;deadline_=now+5000;return;
        }
        Check(now<=deadline_,"trap test timed out waiting for live state");
        const auto records=Records(h);const auto actors=h.scene_renderer->DynamicWorldActorCount();const auto rage=h.players.Slots()[0].progress.rage;
        if(phase_==1u){
            const auto expected=actions_+1u;if(records<expected)return;
            Check(records==expected && actors==baseline_+expected && rage==60-static_cast<int>(15u*expected),"trap C input did not create the expected actor and deduct exactly 15 rage");
            ++actions_;Write(h,"cast",records);
            if(actions_<4u){Key();deadline_=now+5000;return;}
            Key();phase_=2;deadline_=now+5000;return;
        }
        if(phase_==2u){
            const auto& hint=h.interaction_hints->View();const auto original=h.interaction_text.find(0x6cu);
            Check(original!=h.interaction_text.end(),"trap insufficient-rage source text missing");
            if(!hint.visible)return;
            Check(hint.text==original->second && rage==0 && records==4u && actors==baseline_+4u,"trap insufficient-rage branch changed state or displayed the wrong hint");
            Write(h,"insufficient",records);capture_=1u;fifth_at_=now;phase_=3;deadline_=now+20000;return;
        }
        if(phase_==3u && now-fifth_at_>=11000u && records==0u && actors==baseline_){
            Check(rage==0,"trap retirement changed rage");Write(h,"retired",records);capture_=2u;log_<<"test Scene Trap C/insufficient/retirement passed"<<std::endl;phase_=4;
        }
    }
};
}
