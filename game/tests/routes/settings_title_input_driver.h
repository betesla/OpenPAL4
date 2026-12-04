#pragma once
#include "core/characters/player_display_settings.h"
#include <SDL.h>
#include <optional>
#include <stdexcept>
struct SettingsTitleObservation {
    bool title_visible{},settings_visible{},host_voice{},actual_voice{};
    std::optional<bool> draft_voice,stored_voice;
    pal4::portable::PlayerDisplaySettings display;
};
// The caller sends keys through SDL; this driver only observes real owners.
class SettingsTitleInputDriver final {
    enum class Phase {title,open,audio,row1,row2,row3,toggle,apply_select,apply,applied,closed,done};
    Phase phase_{Phase::title};unsigned moves_{};bool initial_voice_{};
    std::optional<pal4::portable::PlayerDisplaySettings> initial_display_;
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
public:
    bool Complete()const noexcept{return phase_==Phase::done;}
    bool InitialVoice()const {Check(initial_display_.has_value(),"Settings test has not started");return initial_voice_;}
    bool ExpectedVoice()const {return !InitialVoice();}
    std::optional<SDL_Keycode> Step(const SettingsTitleObservation& live){
        if(!initial_display_){initial_display_=live.display;initial_voice_=live.host_voice;Check(live.actual_voice==initial_voice_,"Settings initial VoiceEnabled owner mismatch");}
        Check(live.display==*initial_display_,"Settings test changed display settings");
        switch(phase_){
        case Phase::title:
            Check(live.title_visible&&!live.settings_visible,"Settings test expected title");
            if(moves_++<7u)return SDLK_DOWN;phase_=Phase::open;return SDLK_RETURN;
        case Phase::open:
            Check(live.settings_visible&&!live.title_visible,"Settings did not open from title");phase_=Phase::audio;return SDLK_TAB;
        case Phase::audio:phase_=Phase::row1;return SDLK_DOWN;
        case Phase::row1:phase_=Phase::row2;return SDLK_DOWN;
        case Phase::row2:phase_=Phase::row3;return SDLK_DOWN;
        case Phase::row3:
            Check(live.settings_visible&&live.draft_voice&&*live.draft_voice==initial_voice_,"Settings initial voice draft missing");phase_=Phase::toggle;return SDLK_RIGHT;
        case Phase::toggle:
            Check(live.draft_voice&&*live.draft_voice!=initial_voice_,"Settings voice draft did not toggle");
            Check(live.host_voice==initial_voice_&&live.actual_voice==initial_voice_,"Settings draft applied before confirmation");phase_=Phase::apply_select;return SDLK_DOWN;
        case Phase::apply_select:phase_=Phase::apply;return SDLK_RETURN;
        case Phase::apply:
            Check(live.settings_visible&&live.host_voice!=initial_voice_&&live.actual_voice==live.host_voice,"Settings apply did not change the real voice owner");
            Check(live.stored_voice&&*live.stored_voice==live.host_voice,"Settings voice was not persisted to private file");phase_=Phase::applied;return SDLK_ESCAPE;
        case Phase::applied:
            Check(live.title_visible&&!live.settings_visible,"Settings did not return to title");phase_=Phase::closed;return {};
        case Phase::closed:phase_=Phase::done;return {};
        case Phase::done:return {};
        }
        throw std::logic_error("invalid Settings title test phase");
    }
};
