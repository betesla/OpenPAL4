#pragma once
#include "native_combat_command_input.h"
#include <filesystem>
#include <fstream>
#include <functional>
namespace pal4::rmlui::test {
// Natural single-target steal input. Success and failure are both legitimate
// original outcomes; real pickup notifications must agree with inventory.
class NativeCombatStuntSmoke final {
    enum class Stage {ready,page,skip_actor,wait_turn,cancelled,target,cancel_target,reopen,confirm,cast,done};
    Stage stage_{};unsigned due_{},actor_{},record_{},task_before_{},casts_before_{},task_{},target_{},turns_{},cost_{},failures_{};
    int sp_before_{},money_before_{};
    std::map<unsigned,unsigned> inventory_;
    std::shared_ptr<portable::ControlPageView> page_;
    void Open(const NativeSmokeObservation& o){CombatControlClick(o,*o.presentation->CombatAction(),"BtnStunt");}
    void Select(const NativeSmokeObservation& o,bool cancel){CombatListClick(o,*page_,record_,cancel);}
    void Uncommitted(const NativeSmokeObservation& o){const auto a=CombatPlayerAction(o,actor_);
        if(a.task!=task_before_||a.sp!=sp_before_||a.stunt_casts!=casts_before_||o.combat_inventory!=inventory_||o.combat_money!=money_before_||o.combat_pickup_failures!=failures_||!o.combat_picked_properties.empty()||o.combat_picked_money)
            throw std::runtime_error("Stunt cancel/target selection changed actual resources, replay or pickup state");
    }
public:
    bool Complete()const noexcept{return stage_==Stage::done;}
    bool Released()const{return page_&&!page_->Snapshot().document_open;}
    void Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(frame<due_||Complete())return;
        const auto view=o.presentation->CombatAction();
        const bool ready=o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true);
        if(stage_==Stage::wait_turn){if(ready){stage_=Stage::ready;due_=frame+2;}return;}
        if(stage_==Stage::ready){
            if(!ready)return;
            const auto observed=CombatPlayerAction(o,o.combat_action_actor);
            std::ofstream trace(output/"combat-stunt-turns.jsonl",std::ios::app);
            trace<<"{\"frame\":"<<frame<<",\"attempt\":"<<(turns_+1u)<<",\"actor\":"<<o.combat_action_actor
                <<",\"task\":"<<observed.task<<",\"sp\":"<<observed.sp<<",\"casts\":"<<observed.stunt_casts
                <<",\"button_enabled\":"<<(view->IsEnabled("BtnStunt")?"true":"false")<<"}\n";
            if(++turns_>4)throw std::runtime_error("natural archive has no usable learned single-target steal across four turns");
            if(!view->IsEnabled("BtnStunt")){CombatControlClick(o,*view,"BtnDefend");stage_=Stage::wait_turn;due_=frame+12;return;}
            actor_=o.combat_action_actor;const auto a=CombatPlayerAction(o,actor_);task_before_=a.task;casts_before_=a.stunt_casts;sp_before_=a.sp;
            inventory_=o.combat_inventory;money_before_=o.combat_money;failures_=o.combat_pickup_failures;
            page_=o.presentation->CombatStuntSelector();if(!page_)throw std::runtime_error("modern Stunt selector factory missing");
            Open(o);stage_=Stage::page;due_=frame+2;return;
        }
        if(stage_==Stage::page){
            if(!page_->Presented()||!o.combat_selectors_legacy_hidden)throw std::runtime_error("Stunt selection did not use modern page");
            const auto rows=page_->ListSnapshot("List");
            std::ofstream diagnostic(output/"combat-stunt-source.json");diagnostic<<"{\"actor\":"<<actor_<<",\"sp\":"<<sp_before_<<",\"turns\":"<<turns_<<",\"learned\":[";bool first=true;
            for(const auto& s:o.combat_stunts){if(!first)diagnostic<<',';first=false;diagnostic<<"{\"id\":"<<s.id<<",\"skill\":"<<s.skill<<",\"function\":"<<s.function<<",\"cost\":"<<s.sp_cost<<",\"target\":"<<s.target_type<<'}';}
            diagnostic<<"]}";
            for(const auto& row:rows.rows)if(!record_&&!row.dimmed)for(const auto& s:o.combat_stunts)
                if(s.id==row.key&&s.target_type==2u&&(s.function==9107u||s.function==9108u)&&s.sp_cost>0u&&s.sp_cost<=unsigned(sp_before_)&&!s.money_cost&&!s.item_cost){record_=s.id;cost_=s.sp_cost;break;}
            if(!record_){QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=Stage::skip_actor;due_=frame+2;return;}
            Uncommitted(o);capture(output/"combat-stunt-selector.rgba");Select(o,true);stage_=Stage::cancelled;due_=frame+2;return;
        }
        if(stage_==Stage::skip_actor){
            if(!ready)return;Uncommitted(o);CombatControlClick(o,*view,"BtnDefend");stage_=Stage::wait_turn;due_=frame+12;return;
        }
        if(stage_==Stage::cancelled){
            Uncommitted(o);if(!page_->Presented())throw std::runtime_error("cancelled Stunt row click closed page");Select(o,false);stage_=Stage::target;due_=frame+2;return;
        }
        if(stage_==Stage::target){
            Uncommitted(o);if(!o.combat_target_actor)return;
            if(page_->Presented()||page_->Snapshot().document_open)throw std::runtime_error("Stunt row confirmation retained selector document");
            capture(output/"combat-stunt-target.rgba");QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=Stage::cancel_target;due_=frame+2;return;
        }
        if(stage_==Stage::cancel_target){
            Uncommitted(o);if(!ready)return;
            if(o.combat_action_actor!=actor_)throw std::runtime_error("Stunt target cancel changed source actor");Open(o);stage_=Stage::reopen;due_=frame+2;return;
        }
        if(stage_==Stage::reopen){
            Uncommitted(o);if(!page_->Presented())throw std::runtime_error("Stunt selector did not reopen after target cancel");Select(o,false);stage_=Stage::confirm;due_=frame+2;return;
        }
        if(stage_==Stage::confirm){
            Uncommitted(o);if(!o.combat_target_actor)return;target_=o.combat_target_actor;
            const auto hp=o.combat_monster_hp.find(target_);if(hp==o.combat_monster_hp.end()||hp->second<=0)throw std::runtime_error("Stunt target is not a living original Monster");
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=Stage::cast;due_=frame+2;return;
        }
        if(stage_==Stage::cast){
            const auto a=CombatPlayerAction(o,actor_);
            if(a.domain==ObservedCombatPlayerAction::Domain::stunt&&a.task!=task_before_)task_=a.task;
            if(a.stunt_casts>casts_before_+1u)throw std::runtime_error("one single-target Stunt produced multiple casts");
            const bool picked=!o.combat_picked_properties.empty()||o.combat_picked_money>0;
            if(task_&&a.stunt_casts==casts_before_+1u&&(picked||o.combat_pickup_failures>failures_)){
                if(a.sp!=sp_before_-int(cost_))throw std::runtime_error("actual Stunt SP deduction differs from source record cost");
                auto expected=inventory_;for(const auto& [id,count]:o.combat_picked_properties)expected.at(id)+=count;
                if(o.combat_inventory!=expected||o.combat_money!=money_before_+int(o.combat_picked_money))throw std::runtime_error("Stunt pickup events disagree with actual inventory or money");
                capture(output/"combat-stunt-result.rgba");std::ofstream report(output/"combat-stunt.json");
                report<<"{\"status\":\"passed\",\"selector_backend\":\"rmlui\",\"ordinary_pointer\":true,\"row_cancel_preserved\":true,\"target_cancel_preserved\":true,\"selector_reopened\":true,\"actual_stunt_domain\":true,\"pickup_inventory_verified\":true,\"steal_succeeded\":"<<(picked?"true":"false")<<",\"learned_record\":"<<record_
                    <<",\"source_actor\":"<<actor_<<",\"target_actor\":"<<target_<<",\"replay_task\":"<<task_<<",\"source_sp_cost\":"<<cost_<<",\"sp_before\":"<<sp_before_<<",\"sp_after\":"<<a.sp<<",\"casts_before\":"<<casts_before_<<",\"casts_after\":"<<a.stunt_casts<<",\"pickup_failures\":"<<o.combat_pickup_failures-failures_<<",\"picked_money\":"<<o.combat_picked_money<<",\"picked_properties\":[";
                bool first=true;for(const auto& [id,count]:o.combat_picked_properties){if(!first)report<<',';first=false;report<<"["<<id<<','<<count<<']';}
                report<<"],\"source_turns\":"<<turns_<<",\"complete_battle\":false,\"all_ui_migrated\":false}";report.close();if(!report)throw std::runtime_error("Stunt command receipt");stage_=Stage::done;
            }
        }
    }
};
}
