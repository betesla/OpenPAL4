#pragma once
#include "native_combat_command_input.h"
#include <filesystem>
#include <fstream>
#include <functional>
namespace pal4::rmlui::test {
// Selects owned recovery supplies and injured real Players through ordinary
// window input. No state writes, inventory grants or second healing formula.
class NativeCombatPropertySmoke final {
    enum class Stage {ready,page,cancelled,target,cancel_target,reopen,confirm,use,done};
    Stage stage_{};unsigned due_{},actor_{},record_{},target_{},task_before_{},task_{},categories_{},target_keys_{};
    int hp_before_{},hp_after_{};
    std::map<unsigned,unsigned> inventory_;
    std::shared_ptr<portable::ControlPageView> page_;
    void Open(const NativeSmokeObservation& o){CombatControlClick(o,*o.presentation->CombatAction(),"BtnArticle");}
    void Select(const NativeSmokeObservation& o,bool cancel){CombatListClick(o,*page_,record_,cancel);}
    void Uncommitted(const NativeSmokeObservation& o){
        if(CombatPlayerAction(o,actor_).task!=task_before_||o.combat_inventory!=inventory_)
            throw std::runtime_error("Property cancel/target selection changed actual replay or inventory");
    }
    bool Target(const NativeSmokeObservation& o,unsigned frame){
        if(!o.combat_target_actor)return false;
        if(o.combat_target_actor==target_){target_keys_=0;return true;}
        if(++target_keys_>8)throw std::runtime_error("Property target navigation did not reach actual injured Player");
        QueueSmokeKey(o.window,VK_RIGHT,205);due_=frame+2;return false;
    }
public:
    bool Complete()const noexcept{return stage_==Stage::done;}
    bool Released()const{return page_&&!page_->Snapshot().document_open;}
    void Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(frame<due_||Complete())return;
        const auto view=o.presentation->CombatAction();
        if(stage_==Stage::ready){
            if(o.game_state!=3||!view||!view->Presented()||!view->IsVisible("StaticControlPanel",true))return;
            if(!view->IsEnabled("BtnArticle"))throw std::runtime_error("natural archive actor has no usable Property action");
            actor_=o.combat_action_actor;task_before_=CombatPlayerAction(o,actor_).task;inventory_=o.combat_inventory;
            for(const auto& a:o.combat_player_actions)if(a.hp>0&&a.hp<a.max_hp){target_=a.actor;break;}
            if(!target_)throw std::runtime_error("natural archive has no injured living Player for Property recovery");
            page_=o.presentation->CombatPropertySelector();if(!page_)throw std::runtime_error("modern Property selector factory missing");
            Open(o);stage_=Stage::page;due_=frame+2;return;
        }
        if(stage_==Stage::page){
            if(!page_->Presented()||!o.combat_selectors_legacy_hidden)throw std::runtime_error("Property selection did not use modern page");
            const auto rows=page_->ListSnapshot("List");
            std::ofstream diagnostic(output/"combat-property-source.json");diagnostic<<"{\"actor\":"<<actor_<<",\"target\":"<<target_<<",\"category_attempt\":"<<categories_<<",\"rows\":[";bool first=true;
            for(const auto& row:rows.rows){if(!first)diagnostic<<',';first=false;diagnostic<<"{\"id\":"<<row.key<<",\"disabled\":"<<(row.dimmed?"true":"false")<<'}';}
            diagnostic<<"],\"owned_definitions\":[";first=true;
            for(const auto& p:o.combat_properties){if(!first)diagnostic<<',';first=false;diagnostic<<"{\"id\":"<<p.id<<",\"skill\":"<<p.skill<<",\"function\":"<<p.function<<",\"target\":"<<p.target_type<<",\"restores_hp\":"<<(p.restores_hp?"true":"false")<<'}';}
            diagnostic<<"]}";
            for(const auto& row:rows.rows)if(!record_&&!row.dimmed)for(const auto& p:o.combat_properties)
                if(p.id==row.key&&p.restores_hp&&p.target_type==1u&&inventory_.at(row.key)){record_=row.key;break;}
            if(!record_){if(++categories_>=3)throw std::runtime_error("natural archive lacks owned single-target HP recovery; see combat-property-source.json");
                QueueSmokeKey(o.window,VK_RIGHT,205);due_=frame+2;return;}
            Uncommitted(o);capture(output/"combat-property-selector.rgba");Select(o,true);stage_=Stage::cancelled;due_=frame+2;return;
        }
        if(stage_==Stage::cancelled){
            Uncommitted(o);if(!page_->Presented())throw std::runtime_error("cancelled Property row click closed page");
            Select(o,false);stage_=Stage::target;due_=frame+2;return;
        }
        if(stage_==Stage::target){
            Uncommitted(o);if(!Target(o,frame))return;
            if(page_->Presented()||page_->Snapshot().document_open)throw std::runtime_error("Property row confirmation retained selector document");
            capture(output/"combat-property-target.rgba");QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=Stage::cancel_target;due_=frame+2;return;
        }
        if(stage_==Stage::cancel_target){
            Uncommitted(o);if(!view||!view->Presented()||!view->IsVisible("StaticControlPanel",true))return;
            if(o.combat_action_actor!=actor_)throw std::runtime_error("Property target cancel changed source actor");
            Open(o);stage_=Stage::reopen;due_=frame+2;return;
        }
        if(stage_==Stage::reopen){
            Uncommitted(o);if(!page_->Presented())throw std::runtime_error("Property selector did not reopen after target cancel");
            Select(o,false);stage_=Stage::confirm;due_=frame+2;return;
        }
        if(stage_==Stage::confirm){
            Uncommitted(o);if(!Target(o,frame))return;
            const auto target=CombatPlayerAction(o,target_);hp_before_=target.hp;
            if(hp_before_<=0||hp_before_>=target.max_hp)throw std::runtime_error("Property recovery target must remain injured and alive");
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=Stage::use;due_=frame+2;return;
        }
        if(stage_==Stage::use){
            const auto a=CombatPlayerAction(o,actor_);
            if(a.domain==ObservedCombatPlayerAction::Domain::property&&a.task!=task_before_)task_=a.task;
            auto expected=inventory_;--expected.at(record_);
            if(o.combat_inventory!=inventory_&&o.combat_inventory!=expected)throw std::runtime_error("Property changed unrelated stock or consumed more than one");
            const auto target=CombatPlayerAction(o,target_);
            if(task_&&o.combat_inventory==expected&&target.hp>hp_before_){
                hp_after_=target.hp;capture(output/"combat-property-recovered.rgba");
                std::ofstream report(output/"combat-property.json");
                report<<"{\"status\":\"passed\",\"selector_backend\":\"rmlui\",\"ordinary_pointer\":true,\"row_cancel_preserved\":true,\"target_cancel_preserved\":true,\"selector_reopened\":true,\"actual_property_domain\":true,\"unrelated_inventory_preserved\":true,\"owned_record\":"<<record_
                    <<",\"source_actor\":"<<actor_<<",\"target_actor\":"<<target_<<",\"replay_task\":"<<task_<<",\"stock_before\":"<<inventory_.at(record_)<<",\"stock_after\":"<<expected.at(record_)<<",\"hp_before\":"<<hp_before_<<",\"hp_after\":"<<hp_after_<<",\"complete_battle\":false,\"all_ui_migrated\":false}";
                report.close();if(!report)throw std::runtime_error("Property command receipt");stage_=Stage::done;
            }
        }
    }
};
}
