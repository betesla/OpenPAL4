#include "combat_start_original_input.h"
#include "combat_end_original_graphics.h"
#include "../../app/combat/input.h"
#include "core/combat/combat_system_start_render.h"
#include "core/combat/combat_camera_provider.h"
#include <SDL.h>
#include <stdexcept>
namespace pal4::portable {
struct CombatStartOriginalInput::Impl final {
    ChapterCombatSystemOwner& system;CombatEndOriginalGraphics& graphics;NativeScriptEventRouter& router;
    std::unique_ptr<pal4::sdl_game::ChapterCombatInput> input;
    std::uint32_t previous{};bool closed{};
    Impl(ChapterCombatSystemOwner& s,CombatEndOriginalGraphics& g,NativeScriptEventRouter& r):system(s),graphics(g),router(r){}
};
CombatStartOriginalInput::CombatStartOriginalInput(ChapterCombatSystemOwner& s,CombatEndOriginalGraphics& g,NativeScriptEventRouter& r)
    :impl_(std::make_unique<Impl>(s,g,r)){}
CombatStartOriginalInput::~CombatStartOriginalInput(){try{Close();}catch(...){std::terminate();}}
void CombatStartOriginalInput::BindStart(CombatStartOwner& start){
    auto& p=*impl_;if(p.input || p.closed)throw std::logic_error("Combat input Start already bound or retired");
    p.input=std::make_unique<pal4::sdl_game::ChapterCombatInput>(p.system,start,p.graphics.Renderer(),p.graphics.Camera(),p.graphics.RenderSlot(),
        [&p]{return p.graphics.RenderSlot().DispatchPending(p.graphics.Camera()).has_value();},p.router);
}
bool CombatStartOriginalInput::Available()const noexcept{return !impl_->closed && impl_->input && impl_->input->Available();}
bool CombatStartOriginalInput::Installed()const noexcept{return impl_->input && impl_->input->Installed();}
void CombatStartOriginalInput::Install(){
    auto& p=*impl_;if(!Available())throw std::logic_error("Combat SDL input unavailable");
    p.previous=p.graphics.RenderSlot().GetRenderCallback();p.input->Install();
}
void CombatStartOriginalInput::Close(){auto& p=*impl_;if(p.closed)return;if(p.input)p.input->Close();p.closed=true;}
CombatStartInputCallbackProvider& CombatStartOriginalInput::Provider(){if(!Installed())throw std::logic_error("Combat input is not installed");return impl_->input->Provider();}
void CombatStartOriginalInput::VerifyPointerDispatch(){
    auto& p=*impl_;if(!Installed() || p.graphics.RenderSlot().GetRenderCallback()!=CombatSystemStartRender::kRenderCallback)
        throw std::logic_error("Combat SDL pointer callback inactive");
    int width{},height{};SDL_GetWindowSize(p.graphics.Window(),&width,&height);if(width<=0 || height<=0)throw std::logic_error("Combat SDL window has no viewport");
    SDL_Event event{};event.type=SDL_MOUSEMOTION;event.motion.windowID=SDL_GetWindowID(p.graphics.Window());event.motion.x=width/2;event.motion.y=height/2;
    p.graphics.RenderSlot().ObserveEvent(event);auto active=p.graphics.Camera().Activate();
    if(!p.input->DispatchPending())throw std::logic_error("Combat SDL pointer did not reach its real target dispatcher");
}
void CombatStartOriginalInput::VerifyPointerRetired(){
    auto& p=*impl_;if(Installed() || p.graphics.RenderSlot().GetRenderCallback()!=p.previous)
        throw std::logic_error("Combat SDL pointer callback was not restored");
    SDL_Event event{};event.type=SDL_MOUSEMOTION;event.motion.windowID=SDL_GetWindowID(p.graphics.Window());event.motion.x=1;event.motion.y=1;
    p.graphics.RenderSlot().ObserveEvent(event);auto active=p.graphics.Camera().Activate();
    if(p.input->DispatchPending())throw std::logic_error("retired Combat SDL pointer still dispatched");
}
}
