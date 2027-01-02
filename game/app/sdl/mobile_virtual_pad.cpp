#include "mobile_virtual_pad.h"
#include <atomic>
#include <string_view>

namespace pal4::sdl_game {
namespace {
std::atomic<Uint32> padEventType{},nextPadGeneration{1};
enum PadKey {padA=-1,padB=-2,padX=-3,padY=-4};
}

void MobileVirtualPad::Post(Uint32 generation,const char* name,bool down){
    SDL_Event e{};
    e.type=padEventType.load();
    if(!e.type || !name)return;
    const std::string_view id(name);
    const int code=id=="a"?padA:id=="b"?padB:id=="x"?padX:id=="jump"?padY:
        id=="enter"?SDLK_RETURN:id=="esc"?SDLK_ESCAPE:SDL_GetKeyFromName(name);
    if(!code || (!down && code>0 && code!=SDLK_SPACE))return;
    e.user.windowID=static_cast<Uint32>(generation);
    e.user.code=code;
    e.user.data1=down?&padEventType:nullptr;
    SDL_PushEvent(&e);
}

MobileVirtualPad::MobileVirtualPad(std::unique_ptr<Overlay> overlay):overlay_(std::move(overlay)){
    if(!overlay_)return;
    eventType_=SDL_RegisterEvents(1);
    if(eventType_==Uint32(-1))return;
    padEventType.store(eventType_);
    enabled_=true;
}

MobileVirtualPad::~MobileVirtualPad(){
    if(enabled_)padEventType.store(0);
}

void MobileVirtualPad::Sync(TouchControls& controls, Page page){
    if(!enabled_)return;
    controls.UseExternalButtons(true);
    const bool jump=page==Page::field && controls.JumpVisible();
    const auto hint=controls.Layout().hint;
    if(page_==page && jump_==jump && hint_==hint)return;
    hint_=hint;
    if(page_!=page){
        controls.ResetExternalButtons();
        generation_=nextPadGeneration.fetch_add(1);
        page_=page;
        systemPage_=-1;map_=help_=false;
    }
    jump_=jump;
    if(!overlay_->Present(LayoutFor(page),generation_,jump,hint)){
        padEventType.store(0);
        controls.ResetExternalButtons();
        controls.UseExternalButtons(false);
        enabled_=false;
        overlay_.reset();
    }
}

bool MobileVirtualPad::Consume(SDL_Event& e,TouchControls& controls){
    if(!enabled_ || e.type!=eventType_)return false;
    if(e.user.windowID!=generation_ || page_==Page::hidden)return true;
    int code=e.user.code;
    const bool down=e.user.data1!=nullptr;
    if(page_==Page::field && code==SDLK_SPACE)code=padA;
    if(page_==Page::selector){
        if(code==padA)code=SDLK_RETURN;
        if(code==padB)code=SDLK_ESCAPE;
    }
    if(code<0){
        if(code>=padY && (code!=padY || jump_ || !down))
            controls.ExternalButton(static_cast<TouchButton>(-code-1),down);
        return true;
    }
    if(!down)return true;
    if(code==SDLK_F8){screenshot_=true;return true;}
    if(page_==Page::field){
        if(code>=SDLK_F1 && code<=SDLK_F7){systemPage_=code-SDLK_F1;return true;}
        if(code==SDLK_ESCAPE){systemPage_=0;return true;}
        if(code==SDLK_F9){help_=true;return true;}
        if(code==SDLK_m){map_=true;return true;}
        if(code==SDLK_r){
            speed_=(speed_+1)%3;
            overlay_->ShowSpeed(speed_);
            return true;
        }
    }
    e={};e.type=SDL_KEYDOWN;e.key.state=SDL_PRESSED;
    e.key.keysym.sym=code;e.key.keysym.scancode=SDL_GetScancodeFromKey(code);
    return false;
}
} // namespace pal4::sdl_game
