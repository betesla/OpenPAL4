#include "rmlui_combat_main.h"

#include "combat_joint_result.h"
#include "../../app/combat/main_input.h"
#include "ui_frame_manager.h"
#include "core/combat/battle_session.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_start_owner.h"
#include <stdexcept>

namespace pal4::sdl_game {
namespace {constexpr auto mainPage=RmlCombatPages::Page::main;}

struct RmlCombatMain::Impl {
    RmlCombatPages& pages;
    portable::ControlPageView& view;
    ::ChapterUiFrameManager& frames;
    ::ChapterCombatJointResult joint;
    ::ChapterCombatMainInput input;
    std::uint32_t console,event{};
    bool active{},dispatching{};

    Impl(RmlCombatPages& ui,::ChapterUiFrameManager& manager,std::uint32_t token,
        portable::ChapterCombatSystemOwner& system,portable::CombatStartOwner& start,
        portable::ChapterCombatBattleSession& battle,::ChapterCombatPlayerReady& ready,NativeScriptEventRouter& router)
        :pages(ui),view(pages.View(mainPage)),frames(manager),
         joint(::ChapterCombatJointResult::Presentation{
            token,[this]{return view.Presented();},
            [this](bool show){
                view.SetVisible("ImgJointAttackHint",show);
                view.SetInputBlocker("Root",show);
            },
            [this](bool recursive){return view.IsVisible("ImgJointAttackHint",recursive);},{}},
            system,start.Registry(),battle.Attacks(),battle.Stats(),router,battle.Joint()),
         input(frames,system,start,battle.Targets(),router,battle.Stats(),joint,battle.Joint()),console(token){
        if(!start.StageEntry())throw std::logic_error("Combat Main requires an active stage");
        input.BindRepeatAction(ready,battle.Attacks());
        event=frames.Memory().Allocate(20u);
    }
    void Hide(){
        if(active)joint.Unbind();
        active=false;
        view.SetInputBlocker("Root",false);
        view.SetVisible("ImgJointAttackHint",false);
        pages.SetVisible(mainPage,false);
    }
};

RmlCombatMain::RmlCombatMain(RmlCombatPages& pages,::ChapterUiFrameManager& frames,std::uint32_t console,
    portable::ChapterCombatSystemOwner& system,portable::CombatStartOwner& start,
    portable::ChapterCombatBattleSession& battle,::ChapterCombatPlayerReady& ready,NativeScriptEventRouter& router)
    :impl_(std::make_unique<Impl>(pages,frames,console,system,start,battle,ready,router)){}
RmlCombatMain::~RmlCombatMain(){try{Close();}catch(...){std::terminate();}}
void RmlCombatMain::SetVisible(bool value){
    auto& p=*impl_;
    if(!p.event)throw std::logic_error("Combat Main has retired");
    if(p.active==value)return;
    if(!value){p.Hide();return;}
    p.view.SetVisible("ImgJointAttackHint",false);
    p.pages.SetVisible(mainPage,true);
    try{p.joint.Bind();p.active=true;}
    catch(...){p.Hide();throw;}
}
bool RmlCombatMain::Key(std::uint32_t key){
    auto& p=*impl_;
    if(!p.active)return false;
    if(p.dispatching)throw std::logic_error("Combat Main input reentered");
    p.dispatching=true;
    struct Reset{bool& value;~Reset(){value=false;}} reset{p.dispatching};
    p.frames.Memory().WriteDword(p.event+16u,key);
    return CombatConsoleWindow::ProcessCombatEvent(p.console,p.event,p.input);
}
bool RmlCombatMain::Pointer(const portable::ControlPointerEvent& event){
    auto& p=*impl_;
    return p.active && event.kind==portable::ControlPointerEvent::Kind::activate && p.joint.Click();
}
void RmlCombatMain::Close(){
    auto& p=*impl_;
    if(!p.event)return;
    if(p.dispatching)throw std::logic_error("Combat Main retirement during input");
    if(p.active)p.Hide();
    p.input.UnbindRepeatAction();
    (void)p.frames.Memory().Free(p.event);
    p.event=0;
}
}
