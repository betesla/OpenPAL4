#include "input.h"
#include "combat_callback_slot.h"
#include "core/combat/combat_system_start_render.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_target_input_owner.h"
#include <stdexcept>

namespace pal4::sdl_game {
struct ChapterCombatInput::Impl final : portable::ICombatTargetInputState {
    portable::ChapterCombatSystemOwner& system;portable::CombatStartOwner& start;
    portable::CombatSceneRender& renderer;portable::CombatCameraProvider& camera;
    CombatCallbackSlot& slot;std::function<bool()> dispatch;NativeScriptEventRouter& router;
    std::unique_ptr<portable::CombatTargetInputOwner> target;
    std::unique_ptr<portable::CombatTargetHoverInputOwner> hover;
    std::unique_ptr<portable::CombatStartInputCallbackProvider> provider;
    bool closed{};
    Impl(portable::ChapterCombatSystemOwner& s,portable::CombatStartOwner& o,
        portable::CombatSceneRender& r,portable::CombatCameraProvider& c,
        CombatCallbackSlot& v,std::function<bool()> d,NativeScriptEventRouter& e)
        :system(s),start(o),renderer(r),camera(c),slot(v),dispatch(std::move(d)),router(e){
        if(!slot.Uses(s) || !dispatch)throw std::invalid_argument("Combat input requires its live callback slot and dispatch");
    }
    bool InputEnabled() const override{return system.ReadByte(system.Token()+516u)==0u;}
};
ChapterCombatInput::ChapterCombatInput(portable::ChapterCombatSystemOwner& s,portable::CombatStartOwner& o,
    portable::CombatSceneRender& r,portable::CombatCameraProvider& c,CombatCallbackSlot& v,
    std::function<bool()> d,NativeScriptEventRouter& e):impl_(std::make_unique<Impl>(s,o,r,c,v,std::move(d),e)){}
ChapterCombatInput::~ChapterCombatInput(){try{Close();}catch(...){std::terminate();}}
bool ChapterCombatInput::Available()const noexcept{return !impl_->closed && impl_->slot.Available();}
bool ChapterCombatInput::Installed()const noexcept{return impl_->provider && impl_->provider->Installed();}
void ChapterCombatInput::Install(){
    auto& p=*impl_;if(!Available())throw std::logic_error("Combat SDL input unavailable or installed");
    if(p.provider){
        if(p.provider->Available() || p.provider->Installed() || p.slot.Installed() ||
           !p.hover || p.hover->Installed() || !p.target || p.target->Installed() ||
           p.slot.GetRenderCallback()!=p.system.ReadWord(p.system.Token()+428u))
            throw std::logic_error("Combat SDL input callback was not restored");
        p.provider.reset();p.hover.reset();p.target.reset();
    }
    auto* stage=p.start.StageEntry();auto* world=p.start.WorldScene();
    const bool quick=!p.InputEnabled();
    if(!stage || stage->HasWorld()==quick || (quick && world) ||
       (!quick && (!world || !p.renderer.UsesCameraAndWorld(p.camera,*world))))
        throw std::logic_error("Combat SDL input requires the live Start renderer and camera");
    if(!quick){
        for(auto id:stage->Stage())if(!p.renderer.HasActiveActor(id))throw std::logic_error("Combat SDL input Monster renderer absent");
        for(auto id:stage->PlayerStage())if(!p.renderer.HasActiveActor(id))throw std::logic_error("Combat SDL input Player renderer absent");
    }
    const auto previous=p.slot.GetRenderCallback();
    p.target=std::make_unique<portable::CombatTargetInputOwner>(p.system.Token(),p.start.Registry(),*stage,p.renderer,p.camera,p.router,p);
    p.hover=std::make_unique<portable::CombatTargetHoverInputOwner>(*p.target,p.slot);
    p.provider=std::make_unique<portable::CombatStartInputCallbackProvider>(*p.hover,p.slot);
    try{p.provider->Install();if(p.system.ReadWord(p.system.Token()+428u)!=previous ||
        p.slot.GetRenderCallback()!=CombatSystemStartRender::kRenderCallback)
        throw std::logic_error("Combat SDL input did not save the previous callback");}
    catch(...){p.provider.reset();p.hover.reset();p.target.reset();throw;}
}
void ChapterCombatInput::Close(){auto& p=*impl_;if(p.closed)return;if(p.provider)p.provider->Close();p.closed=true;}
bool ChapterCombatInput::DispatchPending(){return impl_->dispatch();}
portable::CombatStartInputCallbackProvider& ChapterCombatInput::Provider(){
    if(!Installed())throw std::logic_error("Combat SDL input is not installed");
    return *impl_->provider;
}
}
