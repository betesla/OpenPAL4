#pragma once
#include "ui/game/introduction_page.h"
#include <SDL.h>
#include <optional>
#include <stdexcept>
// Hidden frontend verification drives the normal SDL queue. It never mutates
// the page/controller directly; every transition is checked on the next frame.
class AboutInputDriver final {
    unsigned stage_{};
    static void Check(bool ok){if(!ok)throw std::runtime_error("SDL original about input transition failed");}
public:
    bool Complete() const{return stage_==10;}
    bool WaitingForTitle() const{return stage_==9;}
    std::optional<SDL_Keycode> Step(const IntroductionPage* page){
        if(Complete())return {};
        if(stage_!=9)Check(page!=nullptr);
        SDL_Keycode key{};
        switch(stage_){
        case 0:Check(page->PanelVisible()&&page->SelectedRecordId()==1&&page->TextSnapshot().scroll==0);key=SDLK_DOWN;break;
        case 1:Check(page->SelectedRecordId()==1&&page->TextSnapshot().scroll==10);key=SDLK_UP;break;
        case 2:Check(page->TextSnapshot().scroll==0);key=SDLK_RIGHT;break;
        case 3:Check(page->SelectedRecordId()==2);key=SDLK_LEFT;break;
        case 4:Check(page->SelectedRecordId()==1);key=SDLK_ESCAPE;break;
        case 5:Check(!page->PanelVisible());key=SDLK_RIGHT;break;
        case 6:Check(!page->PanelVisible());key=SDLK_RETURN;break;
        case 7:Check(page->PanelVisible()&&page->SelectedRecordId()==8);key=SDLK_ESCAPE;break;
        case 8:Check(!page->PanelVisible());key=SDLK_ESCAPE;break;
        case 9:Check(page==nullptr);++stage_;return {};
        }
        ++stage_;return key;
    }
};
