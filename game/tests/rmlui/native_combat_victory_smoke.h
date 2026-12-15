#pragma once
#include "native_combat_command_input.h"
#include "native_caption_observation.h"
#include "ui/game/draw_overlay_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
namespace pal4::rmlui::test {
// Ordinary Attack/target input only. The original battle outcome, report,
// rewards, experience, ending scheduler and Scene return remain authoritative.
class NativeCombatVictorySmoke final {
    enum class Stage {choose,target,task,ending,release,return_scene};Stage stage_{};
    unsigned due_{},commands_{},tasks_{},source_{},previous_task_{},returns_{},post_frames_{},ending_frame_{},value_checks_{};
    bool overlay_selected_{};unsigned source_score_{};
    bool saw_level_hint_{};std::array<std::shared_ptr<portable::ControlPageView>,4> level_hints_;
    bool started_{},saw_report_{},pressed_{};int money_before_{},money_after_{};unsigned reward_money_{};
    LPARAM ending_click_{};
    std::map<unsigned,unsigned> inventory_,expected_,rewards_;
    std::map<std::string,std::string> source_texts_;
    std::map<unsigned,std::array<int,2>> progress_before_,progress_after_;unsigned level_ups_{};
    std::string world_,area_;unsigned story_{};
    std::shared_ptr<portable::ControlPageView> ending_,main_,role_,action_;
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        for(unsigned i=0;i<4;++i)if(auto hint=o.presentation->CombatHint(i+2);hint&&hint->Presented()){
            const auto state=hint->Snapshot();const auto text=state.controls.at("EditMessage").text;
            if(!o.combat_hints_legacy_absent||!state.document_open||!text||text->empty())throw std::runtime_error("actual level-up hint did not replace DLL presentation");
            level_hints_[i]=hint;if(!saw_level_hint_){capture(output/"combat-level-up-hint.rgba");saw_level_hint_=true;}
        }
        if(frame%60u==0){std::ofstream progress(output/"combat-victory-progress.json");progress<<"{\"stage\":"<<unsigned(stage_)<<",\"game_state\":"<<o.game_state<<",\"combat_state\":"<<o.combat_state<<",\"commands\":"<<commands_<<",\"tasks\":"<<tasks_<<",\"ending_visible\":"<<(o.combat_ending_visible?"true":"false")<<",\"ending_step\":"<<o.combat_ending_step<<",\"ending_result\":"<<o.combat_ending_result<<'}';}
        if(world_.empty()&&o.scene&&o.game_state==1){world_=o.world;area_=o.area;story_=o.story;returns_=o.combat_scene_returns;}
        if(o.presentation->TutorialVisible()){QueueSmokeKey(o.window,VK_ESCAPE,1);due_=frame+2;return false;}
        if(frame<due_)return false;
        if(!started_&&SelectNormalCombatIfRequested(o)){due_=frame+2;return false;}
        const auto view=o.presentation->CombatAction();
        if(!started_&&o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)){
            if(world_.empty()||o.combat_monster_hp.empty())throw std::runtime_error("victory requires actual Scene and original Monster roster");
            if(!o.combat_overlay_view_selected)throw std::runtime_error("production combat overlays did not select modern backend while owners are live");overlay_selected_=true;
            inventory_=o.combat_inventory;money_before_=o.combat_money;started_=true;
            for(const auto& a:o.combat_player_actions)if(a.slot<4u)progress_before_[a.slot]={a.level,a.experience};
            ending_=o.presentation->CombatEnding();main_=o.presentation->CombatMain();role_=o.presentation->CombatRole();action_=view;
            if(!ending_)throw std::runtime_error("production Ending value view was not injected");
        }
        if(o.combat_ending_visible&&!saw_report_&&o.combat_ending_result!=3u){
            if(!started_||!commands_||!tasks_||!o.combat_rewards_processed||o.combat_ending_result!=1u)throw std::runtime_error("Ending was not reached by natural result1 victory");
            for(const auto& [actor,hp]:o.combat_monster_hp)if(hp>0)throw std::runtime_error("victory retained living original Monster");
            if(!ending_->Presented()||!o.combat_ending_legacy_hidden||!o.combat_ending_input)throw std::runtime_error("Ending did not replace legacy layout/input");
            rewards_=o.combat_reward_items;reward_money_=o.combat_reward_money;expected_=inventory_;
            for(const auto& [id,count]:rewards_){if(!expected_.contains(id))throw std::runtime_error("victory reward needs equipment ownership observation");expected_.at(id)+=count;}
            money_after_=money_before_+int(reward_money_);
            if(o.combat_inventory!=expected_||o.combat_money!=money_after_)throw std::runtime_error("original processed prize differs from actual inventory/money credit");
            source_texts_=o.combat_ending_texts;if(source_texts_.empty())throw std::runtime_error("Ending actual Player text source missing");
            source_score_=o.combat_ending_score;
            saw_report_=true;ending_frame_=frame;stage_=Stage::ending;capture(output/"combat-ending-initial.rgba");
        }
        if(stage_==Stage::ending){
            if(!o.combat_ending_visible)throw std::runtime_error("Ending closed before visible result/input verification");
            if(o.combat_ending_step!=1u||!ending_->IsVisible("PanelRole0",true)||!ending_->IsVisible("PanelMoney",true))return false;
            const auto state=ending_->Snapshot();
            for(const auto& a:o.combat_player_actions)if(a.slot<4u){progress_after_[a.slot]={a.level,a.experience};if(a.level>progress_before_.at(a.slot)[0])++level_ups_;}
            for(const auto& [name,text]:source_texts_){const auto& expected=name.starts_with("StaticName")?o.combat_ending_texts.at(name):text;
                if(state.controls.at(name).text!=expected)throw std::runtime_error("Ending displayed value differs from original Player source: "+name);++value_checks_;}
            const auto& money=state.controls.at("StaticMoney").text;if(!money||money->find(std::to_string(reward_money_))==money->npos)throw std::runtime_error("Ending source money text missing");
            capture(output/"combat-ending-values.rgba");
            const auto root=ending_->Rectangle("Root");
            ending_click_=SmokeSourcePoint(o.window,root[0]+root[2]*.5f,root[1]+root[3]*(580.f/600.f));
            for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN})if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,ending_click_))throw std::runtime_error("Ending ordinary down input");
            pressed_=true;stage_=Stage::release;due_=frame+2;return false;
        }
        if(stage_==Stage::release){
            if(!o.combat_ending_visible||o.combat_ending_step!=2u||ending_->IsVisible("PanelMoney",false))throw std::runtime_error("Ending did not hide result synchronously from down before release");
            capture(output/"combat-ending-hidden.rgba");if(!PostMessageW(o.window,WM_LBUTTONUP,0,ending_click_))throw std::runtime_error("Ending ordinary release input");
            pressed_=false;stage_=Stage::return_scene;due_=frame+2;return false;
        }
        if(stage_==Stage::return_scene){
            if(o.combat_scene_returns<=returns_||o.game_state!=1||!o.scene)return false;
            if(pressed_||o.world!=world_||o.area!=area_||o.story!=story_||!o.player_scene_ready||o.combat_inventory!=expected_||o.combat_money!=money_after_)throw std::runtime_error("victory Scene return did not retain source scene/awarded resources");
            const auto overlay=o.presentation->DrawOverlay()->Snapshot();
            const auto image_seen=[&](const std::string& name){const auto i=overlay.rendered_images.find(name);return i!=overlay.rendered_images.end()&&i->second;};
            for(const auto* word:{"zhangdoushengli","tedeng2","yideng2","erdeng2","sandeng2"})
                if(image_seen(std::string("zi0/")+word))throw std::runtime_error("victory rendered a retired word image");
            const bool victory=CaptionRenderCount(overlay,UiOverlayCaption::Kind::combat_victory)!=0;
            const bool rank_expected=source_score_<4u,rank=rank_expected&&CaptionRenderCount(overlay,UiOverlayCaption::Kind::combat_rank,source_score_);bool ready{},numbers{};
            for(const auto& [name,count]:overlay.rendered_images)ready|=name.starts_with("zhangdouxiaotouxiang0/")&&count;
            for(const auto& [font,count]:overlay.rendered_fonts)numbers|=(font=="RoleHpDec"||font=="MonsterHpDec")&&count;
            if(!overlay_selected_||!victory||(rank_expected&&!rank)||!ready||!numbers||!overlay.pending.empty()){
                std::cerr<<"Overlay victory selected="<<overlay_selected_<<" victory="<<victory<<" source_score="<<source_score_<<" rank_expected="<<rank_expected<<" rank="<<rank<<" ready="<<ready<<" numbers="<<numbers<<" pending="<<overlay.pending.size()<<'\n';
                for(const auto& [name,count]:overlay.rendered_images)std::cerr<<"Overlay image "<<name<<"="<<count<<'\n';
                for(const auto& [name,count]:overlay.rendered_fonts)std::cerr<<"Overlay font "<<name<<"="<<count<<'\n';
                throw std::runtime_error("actual victory did not render/clear the source-expected modern overlays");
            }
            if(!saw_level_hint_)throw std::runtime_error("actual victory never presented a modern level-up hint");
            for(const auto& hint:level_hints_)if(hint&&(hint->Presented()||hint->Snapshot().document_open))throw std::runtime_error("victory retained independent hint document");
            if(!level_ups_)throw std::runtime_error("selected victory archive did not exercise original level-up");
            for(const auto& [slot,progress]:progress_after_)if(o.combat_persistent_progress.at(slot)!=progress)throw std::runtime_error("victory level/experience did not write back to persistent Player");
            for(const auto& page:{ending_,main_,role_,action_})if(!page||page->Presented()||page->Snapshot().document_open)throw std::runtime_error("victory retained combat document");
            if(++post_frames_<30)return false;capture(output/"combat-victory-return.rgba");
            std::ofstream report(output/"gameplay.json");report<<"{\"status\":\"passed\",\"scope\":\"one original natural result1 victory, modern Ending, actual rewards and Scene continuation\",\"menu_backend\":\"rmlui\",\"action_backend\":\"rmlui\",\"ending_backend\":\"rmlui\",\"console_overlay_backend\":\"rmlui\",\"victory_overlay_rendered\":true,\"victory_live_text\":true,\"retired_victory_word_images_absent\":true,\"rank_overlay_rendered\":"<<(rank?"true":"false")<<",\"rank_overlay_expected\":"<<(rank_expected?"true":"false")<<",\"original_score\":"<<source_score_<<",\"ready_overlay_rendered\":true,\"damage_numbers_rendered\":true,\"overlay_batches_cleared\":true,\"level_up_hint_backend\":\"rmlui\",\"level_up_hint_visible\":true,\"hint_documents_released\":true,\"legacy_hint_layouts_absent\":true,\"actual_victory\":true,\"actual_rewards\":true,\"actual_scene_return\":true,\"ordinary_pointer\":true,\"ending_down_before_release\":true,\"legacy_ending_hidden\":true,\"legacy_ending_input_absent\":true,\"combat_documents_released\":true,\"reward_money\":"<<reward_money_<<",\"money_before\":"<<money_before_<<",\"money_after\":"<<money_after_<<",\"reward_items\":[";
            bool first=true;for(const auto& [id,count]:rewards_){if(!first)report<<',';first=false;report<<"["<<id<<','<<count<<']';}
            report<<"],\"level_up_count\":"<<level_ups_<<",\"persistent_progress_verified\":true,\"player_progress\":[";first=true;
            for(const auto& [slot,progress]:progress_after_){if(!first)report<<',';first=false;const auto before=progress_before_.at(slot);report<<"{\"slot\":"<<slot<<",\"level_before\":"<<before[0]<<",\"level_after\":"<<progress[0]<<",\"experience_before\":"<<before[1]<<",\"experience_after\":"<<progress[1]<<'}';}
            report<<"],\"attack_commands\":"<<commands_<<",\"actual_attack_tasks\":"<<tasks_<<",\"ending_value_checks\":"<<value_checks_<<",\"ending_frame\":"<<ending_frame_<<",\"post_return_scene_frames\":"<<post_frames_<<",\"frames\":"<<frame<<",\"complete_battle\":true,\"all_battle_branches\":false,\"all_ui_migrated\":false,\"full_game_teardown\":false}";report.close();if(!report)throw std::runtime_error("victory receipt");return true;
        }
        if(!started_||saw_report_)return false;
        if(stage_==Stage::target&&o.combat_target_actor){
            const auto hp=o.combat_monster_hp.find(o.combat_target_actor);if(hp==o.combat_monster_hp.end()||hp->second<=0){QueueSmokeKey(o.window,VK_RIGHT,205);due_=frame+2;return false;}
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=Stage::task;due_=frame+2;return false;
        }
        if(stage_==Stage::task){const auto action=CombatPlayerAction(o,source_);if(action.domain==ObservedCombatPlayerAction::Domain::attack&&action.task!=previous_task_){++tasks_;stage_=Stage::choose;}return false;}
        if(stage_==Stage::choose&&o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)&&view->IsEnabled("BtnAttack")){
            if(++commands_>16)throw std::runtime_error("bounded ordinary attacks did not win encounter");source_=o.combat_action_actor;previous_task_=CombatPlayerAction(o,source_).task;
            CombatControlClick(o,*view,"BtnAttack");stage_=Stage::target;due_=frame+2;
        }
        return false;
    }
};
}
