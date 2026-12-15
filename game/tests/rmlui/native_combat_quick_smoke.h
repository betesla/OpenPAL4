#pragma once
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
namespace pal4::rmlui::test {
// Real settings -> encounter -> automatic Quick -> prize -> Scene. No command,
// actor, HP/MP, clock, outcome or reward is injected by this driver.
class NativeCombatQuickSmoke final {
    unsigned stage_{},due_{},quick_frames_{},post_frames_{},returns_{},values_{};
    bool started_{};std::string world_,area_;unsigned story_{};
    int money_before_{},money_after_{};unsigned prize_{};
    std::map<unsigned,unsigned> before_,expected_;
    std::map<unsigned,std::array<int,2>> progress_;
    std::shared_ptr<portable::ControlPageView> quick_,ending_;
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(frame%60u==0u){std::ofstream report(output/"combat-quick-progress.json");report<<"{\"stage\":"<<stage_<<",\"game_state\":"<<o.game_state<<",\"mode\":"<<o.combat_mode<<",\"state\":"<<o.combat_state<<",\"quick_frames\":"<<quick_frames_<<",\"ending\":"<<(o.combat_ending_visible?"true":"false")<<'}';}
        if(world_.empty()&&o.scene&&o.game_state==1u){world_=o.world;area_=o.area;story_=o.story;returns_=o.combat_scene_returns;}
        if(o.presentation->TutorialVisible()){QueueSmokeKey(o.window,VK_ESCAPE,1);return false;}
        if(o.game_state==3u&&o.combat_mode&&o.combat_quick_view&&o.combat_quick_view->Presented()){
            if(o.combat_setting!=1u||o.combat_world_loaded||o.combat_player_models||o.combat_monster_models)
                throw std::runtime_error("Quick must use actual setting1 without loading a Combat world or models");
            if(!started_){
                if(world_.empty()||o.combat_player_actions.empty()||o.combat_monster_hp.empty())throw std::runtime_error("Quick requires actual Scene and real actor rosters");
                quick_=o.combat_quick_view;ending_=o.presentation->CombatEnding();started_=true;
                if(!quick_->Snapshot().document_open||!ending_)throw std::runtime_error("Quick RmlUi document/Ending owner missing");
                capture(output/"combat-quick-active.rgba");
            }
            ++quick_frames_;
        }
        if(started_&&!o.combat_rewards_processed){before_=o.combat_inventory;money_before_=o.combat_money;}
        if(frame<due_)return false;
        if(stage_==0u&&o.combat_ending_visible){
            if(!started_||!quick_frames_||o.combat_ending_result!=1u||!o.combat_rewards_processed)
                throw std::runtime_error("Quick did not reach actual victory/prize processing");
            for(const auto& [a,hp]:o.combat_monster_hp)if(hp>0)throw std::runtime_error("Quick victory retains live Monster");
            if(!ending_->Presented()||!o.combat_ending_legacy_hidden||!o.combat_ending_input)throw std::runtime_error("Quick Ending layout/input not modern");
            expected_=before_;for(const auto& [id,count]:o.combat_reward_items){if(!expected_.contains(id))throw std::runtime_error("Quick prize requires unsupported equipment observation");expected_[id]+=count;}
            prize_=o.combat_reward_money;money_after_=money_before_+int(prize_);
            if(o.combat_inventory!=expected_||o.combat_money!=money_after_)throw std::runtime_error("Quick actual inventory/money differs from original prize");
            stage_=1u;capture(output/"combat-quick-ending.rgba");
        }
        if(stage_==1u){
            if(!o.combat_ending_visible)throw std::runtime_error("Quick Ending closed before input");
            if(o.combat_ending_step!=1u)return false;
            const auto snapshot=ending_->Snapshot();
            for(const auto& [name,text]:o.combat_ending_texts){if(snapshot.controls.at(name).text!=text)throw std::runtime_error("Quick Ending values differ from game source");++values_;}
            if(!values_)throw std::runtime_error("Quick Ending has no source values");
            for(const auto& a:o.combat_player_actions)if(a.slot<4u)progress_[a.slot]={a.level,a.experience};
            capture(output/"combat-quick-ending-values.rgba");
            for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN})if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(400,580)))throw std::runtime_error("Quick Ending down input");
            stage_=2u;due_=frame+2u;return false;
        }
        if(stage_==2u){
            if(!o.combat_ending_visible||o.combat_ending_step!=2u)throw std::runtime_error("Quick Ending down did not advance original step");
            if(!PostMessageW(o.window,WM_LBUTTONUP,0,MAKELPARAM(400,580)))throw std::runtime_error("Quick Ending up input");stage_=3u;due_=frame+2u;return false;
        }
        if(stage_==3u&&o.game_state==1u&&o.scene){
            if(o.world!=world_||o.area!=area_||o.story!=story_||o.combat_scene_returns!=returns_+1u)throw std::runtime_error("Quick returned to a different original Scene");
            if(o.combat_inventory!=expected_||o.combat_money!=money_after_)throw std::runtime_error("Quick prize not retained after Scene return");
            if(quick_->Presented()||quick_->Snapshot().document_open||ending_->Presented()||ending_->Snapshot().document_open)throw std::runtime_error("Quick/Ending document leaked after return");
            for(const auto& [slot,progress]:progress_)if(o.combat_persistent_progress.at(slot)!=progress)throw std::runtime_error("Quick experience/level not written back");
            if(++post_frames_<30u)return false;
            capture(output/"combat-quick-return.rgba");
            std::ofstream report(output/"gameplay.json");report<<"{\"status\":\"passed\",\"scope\":\"one actual setting1 Quick encounter, original prize and Scene return\","
                "\"menu_backend\":\"rmlui\",\"action_backend\":\"rmlui\",\"ending_backend\":\"rmlui\",\"actual_quick_battle\":true,"
                "\"actual_victory\":true,\"actual_rewards\":true,\"no_combat_world_or_models\":true,\"ordinary_ending_input\":true,"
                "\"actual_scene_return\":true,\"documents_released\":true,\"persistent_progress_verified\":true,\"quick_frames\":"<<quick_frames_
                <<",\"ending_value_checks\":"<<values_<<",\"reward_money\":"<<prize_<<",\"post_return_scene_frames\":"<<post_frames_<<",\"frames\":"<<frame
                <<",\"complete_battle\":true,\"all_battle_branches\":false,\"all_ui_migrated\":false}";
            if(!report)throw std::runtime_error("Quick battle receipt");return true;
        }
        return false;
    }
};
}
