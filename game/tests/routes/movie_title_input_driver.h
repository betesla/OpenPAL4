#pragma once
#include <SDL.h>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

// Observations only. The caller queues SDL clicks and returned key events on
// the next frame. Private MovieFlag=1 tests the initial selection; 3 tests
// a tap that must move the selection mask from the first to the second slot.
struct MovieInputObservation {
    bool title_visible{}, gallery_visible{}, slot0_enabled{}, slot1_enabled{};
    bool movie_active{}, movie_loaded{};
    std::uint64_t movie_frames{};
    std::uint32_t movie_flags{};
    std::string movie_member;
};
class MovieTitleInputDriver final {
    enum class Phase { title, gallery, start, running, return_gallery, return_title, done };
    Phase phase_{Phase::title};
    unsigned moves_{};
    bool pointer_played_{};
    std::uint32_t initial_flags_{};
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
public:
    bool Complete()const noexcept{return phase_==Phase::done;}
    template<class ClickSlot>
    std::optional<SDL_Keycode> Step(const MovieInputObservation& live,ClickSlot clickSlot){
        if(!initial_flags_){
            Check(live.movie_flags==1u || live.movie_flags==3u,"Movie test requires private MovieFlag 1 or 3");
            initial_flags_=live.movie_flags;
        }
        Check(live.movie_flags==initial_flags_,"Movie test unlock bits changed");
        const bool second=initial_flags_==3u;
        const bool slots_match=live.slot0_enabled && live.slot1_enabled==second;
        switch(phase_){
        case Phase::title:
            Check(live.title_visible && !live.gallery_visible && !live.movie_active,"Movie test expected title");
            if(moves_++<3u)return SDLK_DOWN;
            phase_=Phase::gallery;return SDLK_RETURN;
        case Phase::gallery:
            Check(live.gallery_visible && !live.title_visible,"Movie gallery did not open");
            Check(slots_match,"Movie gallery ignored original unlock bits");
            phase_=Phase::start;
            clickSlot(second?1u:0u);
            return {};
        case Phase::start:
            Check(!live.gallery_visible && live.movie_active,"unlocked movie did not start");
            Check(live.movie_member==(second?"1L.bik":"Pal4A.bik"),"Movie preview selected wrong PreviewInfo entry");
            phase_=Phase::running;return {};
        case Phase::running:
            Check(live.movie_active,"movie ended before a decoded frame was observed");
            if(!live.movie_loaded || live.movie_frames==0)return {};
            phase_=Phase::return_gallery;return SDLK_ESCAPE;
        case Phase::return_gallery:
            if(live.movie_active)return {};
            Check(live.gallery_visible && !live.title_visible,"Movie skip did not restore gallery");
            Check(slots_match,"Movie gallery unlock state changed after playback");
            if(!pointer_played_){
                pointer_played_=true;
                phase_=Phase::start;return SDLK_RETURN;
            }
            phase_=Phase::return_title;return SDLK_ESCAPE;
        case Phase::return_title:
            Check(live.title_visible && !live.gallery_visible,"Movie gallery did not return to title");
            phase_=Phase::done;return {};
        case Phase::done:return {};
        }
        throw std::logic_error("invalid Movie test phase");
    }
};
