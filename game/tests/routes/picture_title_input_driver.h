#pragma once
#include <SDL.h>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
// Read-only observations; the host sends each returned key through the ordinary
// SDL queue. The driver never sets unlock flags, opens a page, or loads images.
struct PictureTitleObservation {
    bool title_visible{},picture_unlocked{},gallery_visible{},first_enabled{};
    bool viewing{},full_document_open{};
    int selected{},full_index{};
    std::string image;
};
struct PictureTitleKey {SDL_Keycode key{};bool pressed{};bool release_after_press{true};};
class PictureTitleInputDriver final {
    enum class Phase {title,activate,release_shift,preview,first_image,return_preview,return_title,done};
    Phase phase_{Phase::title};unsigned moves_{};
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
public:
    bool Complete()const noexcept{return phase_==Phase::done;}
    std::optional<PictureTitleKey> Step(const PictureTitleObservation& live){
        Check(live.picture_unlocked,"Picture test requires an originally unlocked private pal4.set");
        switch(phase_){
        case Phase::title:
            Check(live.title_visible&&!live.gallery_visible,"Picture test expected title");
            if(moves_++<7u)return PictureTitleKey{SDLK_DOWN,true,true};
            phase_=Phase::activate;return PictureTitleKey{SDLK_LSHIFT,true,false};
        case Phase::activate:
            Check(live.title_visible&&!live.gallery_visible,"Picture title disappeared before activation");
            phase_=Phase::release_shift;return PictureTitleKey{SDLK_RETURN,true,true};
        case Phase::release_shift:
            Check(live.gallery_visible&&!live.title_visible,"Picture gallery did not open with Shift held");
            phase_=Phase::preview;return PictureTitleKey{SDLK_LSHIFT,false,false};
        case Phase::preview:
            Check(live.gallery_visible&&!live.title_visible&&!live.viewing&&live.first_enabled&&live.selected==0,"Picture preview or first original item missing");
            phase_=Phase::first_image;return PictureTitleKey{SDLK_RETURN,true,true};
        case Phase::first_image:
            Check(live.gallery_visible&&live.viewing&&live.full_document_open&&live.full_index==0,"Picture first image view missing");
            Check(live.image.find("01.png")!=std::string::npos,"Picture first image is not original 01.png");
            phase_=Phase::return_preview;return PictureTitleKey{SDLK_ESCAPE,true,true};
        case Phase::return_preview:
            Check(live.gallery_visible&&!live.viewing&&!live.full_document_open&&live.selected==0,"Picture view did not return to preview");
            phase_=Phase::return_title;return PictureTitleKey{SDLK_ESCAPE,true,true};
        case Phase::return_title:
            Check(live.title_visible&&!live.gallery_visible,"Picture preview did not return to title");
            phase_=Phase::done;return {};
        case Phase::done:return {};
        }
        throw std::logic_error("invalid Picture title test phase");
    }
};
