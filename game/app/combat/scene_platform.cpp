#include "scene_platform.h"
#include "core/combat/combat_system_ui.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/session/game_render_system.h"
#include "core/combat/host_actions.h"
#include "core/session/game_session.h"
#include "core/combat/runtime.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_runtime_owner.h"
#include <stdexcept>

namespace pal4::sdl_game {
struct ChapterCombatScenePlatform::Life {};
namespace {
void CheckFlag(std::uint32_t offset) {
    if(offset!=1412u && offset!=1364u)throw std::invalid_argument("unknown Combat render flag");
}
void CheckIndex(std::uint32_t index) {
    if(index>=2u)throw std::invalid_argument("unknown Combat saved flag");
}
}
ChapterCombatScenePlatform::ChapterCombatScenePlatform(portable::ChapterHost& host,CombatSceneUiServices ui,
    portable::ChapterCombatRuntime& request,portable::ChapterCombatSystemOwner& system,
    pal4::GameRenderState& game,pal4::DialogManagerState& settings,
    portable::CombatCameraProvider& camera,ICombatUiFrameManager& frame_manager,
    pal4::ICombatSystemUiRuntime& combat_ui)
    :host_(host),ui_(ui),request_(request),system_(system),game_(game),settings_(settings),
     camera_(camera),frame_manager_(frame_manager),combat_ui_(combat_ui),life_(std::make_shared<Life>()){
    if(!ui_.suppressScenarioDialog || !ui_.closeChoice || !ui_.showChoice)
        throw std::invalid_argument("Combat scene requires live dialog and choice owners");
}
ChapterCombatScenePlatform::~ChapterCombatScenePlatform(){RollbackEntry();life_.reset();}
void ChapterCombatScenePlatform::BindCombat(portable::CombatRuntimeOwner& combat){
    if(combat_)throw std::logic_error("Combat scene platform already bound");
    combat_=&combat;
}
void ChapterCombatScenePlatform::UnbindCombat(portable::CombatRuntimeOwner& combat){
    if(combat_!=&combat || waiting_ ||
       (combat.StatePhase()!=portable::CombatStateLifecycleBridge::Phase::Ready &&
        combat.StatePhase()!=portable::CombatStateLifecycleBridge::Phase::Retired) ||
       combat.WorldLoaded())
        throw std::logic_error("Combat scene platform still active or owner mismatch");
    saved_={};saved_mask_=0;combat_ui_closed_=leave_hint_closed_=false;
    combat_=nullptr;
}
void ChapterCombatScenePlatform::RollbackEntry() noexcept {
    waiting_=false;
    try{ui_.closeChoice();}catch(...){}
    try{ui_.suppressScenarioDialog(false);}catch(...){}
    try{if(saved_mask_&1u)game_.Write(1412u,saved_[0]);}catch(...){}
    try{if(saved_mask_&2u)game_.Write(1364u,saved_[1]);}catch(...){}
    saved_={};saved_mask_=0;combat_ui_closed_=leave_hint_closed_=false;
}
void ChapterCombatScenePlatform::EnableUi(){
    if(saved_mask_){
        if(!combat_ ||
           (combat_->StatePhase()!=portable::CombatStateLifecycleBridge::Phase::Ready &&
            combat_->StatePhase()!=portable::CombatStateLifecycleBridge::Phase::Retired) ||
           combat_->WorldLoaded())
            throw std::logic_error("Combat Entry cannot replace an unretired saved-flag snapshot");
        saved_={};saved_mask_=0;
    }
    combat_ui_closed_=leave_hint_closed_=false;waiting_=false;
    frame_manager_.EnableFrameManager();
}
void ChapterCombatScenePlatform::HideConsole(){portable::ChapterCombatHostActions(host_,request_).HideConsole();}
void ChapterCombatScenePlatform::HideScenarioDialog(){ui_.suppressScenarioDialog(true);}
void ChapterCombatScenePlatform::CloseHint(){
    if(saved_mask_==3u && leave_hint_closed_)return;
    (void)portable::ChapterCombatHostActions(host_,request_).CloseInteractionHint();
    if(saved_mask_==3u)leave_hint_closed_=true;
}
std::uint32_t ChapterCombatScenePlatform::GameFlag(std::uint32_t offset){CheckFlag(offset);return game_.Read(offset);}
void ChapterCombatScenePlatform::SetGameFlag(std::uint32_t offset,std::uint32_t value){CheckFlag(offset);game_.Write(offset,value);}
std::uint32_t ChapterCombatScenePlatform::SavedFlag(std::uint32_t index){CheckIndex(index);if(!(saved_mask_&(1u<<index)))throw std::logic_error("Combat flag was not saved");return saved_[index];}
void ChapterCombatScenePlatform::SetSavedFlag(std::uint32_t index,std::uint32_t value){
    CheckIndex(index);
    if(index==0u && saved_mask_!=0u)
        throw std::logic_error("Combat Entry replaced saved flags before owner retirement");
    saved_[index]=value;saved_mask_|=1u<<index;
    if(index==1u)leave_hint_closed_=false;
}
void ChapterCombatScenePlatform::AssignRequest(std::uint32_t document){request_.AssignRequest(document);}
void ChapterCombatScenePlatform::SetupCamera(){if(!camera_.Setup())throw std::runtime_error("CombatCamera setup failed");}
bool ChapterCombatScenePlatform::ForceNormal(){return system_.ReadByte(system_.Token()+501u)!=0;}
std::uint32_t ChapterCombatScenePlatform::ChoiceMode(){return settings_.Word(0);}
void ChapterCombatScenePlatform::SetWaitingState(){system_.Frame().phase=0;waiting_=true;}
void ChapterCombatScenePlatform::ShowChoice(){
    if(!waiting_ || !combat_)throw std::logic_error("Combat choice requires a bound waiting owner");
    const auto message=host_.interaction_text.find(110u);
    if(message==host_.interaction_text.end())throw std::runtime_error("GameString 110 is missing");
    const std::weak_ptr<Life> weak=life_;
    ui_.showChoice(message->second,[this,weak](std::uint32_t selection){
        if(!weak.lock())return;
        if(!waiting_ || !combat_)throw std::logic_error("Combat choice is no longer active");
        waiting_=false;
        try{(void)combat_->StartAssignedRequest(selection);}
        catch(...){try{ui_.closeChoice();}catch(...){}throw;}
    });
}
void ChapterCombatScenePlatform::ActivateCamera(bool quick){camera_.SelectCamera(quick);}
std::uint8_t ChapterCombatScenePlatform::BeginCombat(std::uint32_t){throw std::logic_error("Combat Start must be routed by CombatRuntimeOwner");}
void ChapterCombatScenePlatform::CloseCombatUi(){
    if(combat_ui_closed_)return;
    (void)pal4::CombatSystemUi::Close(system_.Token(),combat_ui_);
    ui_.closeChoice();ui_.suppressScenarioDialog(false);waiting_=false;
    combat_ui_closed_=true;
}
}
