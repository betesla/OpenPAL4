#pragma once
#include "native_combat_command_input.h"
#include "ui/game/control_page_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
namespace pal4::rmlui::test {
// Drives only ordinary window input. Observations borrow the actual domain and
// actor owners; this driver cannot grant skills, change MP or create tasks.
class NativeCombatMagicSmoke final {
    enum class Stage {ready,page,cancelled,target,cancel_target,reopen,confirm,cast,done};
    Stage stage_{};unsigned due_{},actor_{},record_{},task_before_{},casts_before_{},task_{},target_{},categories_{};
    int mp_before_{},cost_{},hp_before_{},mp_after_{},hp_after_{};
    unsigned casts_after_{};bool saw_cast_hint_{};std::shared_ptr<portable::ControlPageView> cast_hint_;
    std::shared_ptr<portable::ControlPageView> page_;
    void Open(const NativeSmokeObservation& o){CombatControlClick(o,*o.presentation->CombatAction(),"BtnMagic");}
    void Select(const NativeSmokeObservation& o,bool cancel){CombatListClick(o,*page_,record_,cancel);}
    void Uncommitted(const NativeSmokeObservation& o){
        const auto a=CombatPlayerAction(o,actor_);
        if(a.task!=task_before_||a.magic_casts!=casts_before_||a.mp!=mp_before_)
            throw std::runtime_error("Magic cancel/target selection changed actual replay, casts or MP");
    }
public:
    bool Complete()const noexcept{return stage_==Stage::done;}
    bool Released()const{return page_&&!page_->Snapshot().document_open&&cast_hint_&&!cast_hint_->Presented()&&!cast_hint_->Snapshot().document_open;}
    void Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(!saw_cast_hint_&&stage_==Stage::cast)if(auto hint=o.presentation->CombatHint(1);hint&&hint->Presented()){
            const auto state=hint->Snapshot();const auto text=state.controls.at("StaticText").text;
            if(!o.combat_hints_legacy_absent||!state.document_open||!text||text->empty())throw std::runtime_error("actual cast hint did not replace DLL presentation");
            cast_hint_=hint;capture(output/"combat-cast-hint.rgba");saw_cast_hint_=true;
        }
        if(frame<due_||Complete())return;
        const auto view=o.presentation->CombatAction();
        if(stage_==Stage::ready){
            if(o.game_state!=3||!view||!view->Presented()||!view->IsVisible("StaticControlPanel",true))return;
            if(!view->IsEnabled("BtnMagic"))throw std::runtime_error("natural archive actor has no usable Magic action");
            actor_=o.combat_action_actor;const auto a=CombatPlayerAction(o,actor_);task_before_=a.task;casts_before_=a.magic_casts;mp_before_=a.mp;
            page_=o.presentation->CombatMagicSelector();if(!page_)throw std::runtime_error("modern Magic selector factory missing");
            Open(o);stage_=Stage::page;due_=frame+2;return;
        }
        if(stage_==Stage::page){
            if(!page_->Presented()||!o.combat_selectors_legacy_hidden)throw std::runtime_error("Magic selection did not use modern page");
            const auto rows=page_->ListSnapshot("List");
            std::ofstream diagnostic(output/"combat-magic-source.json");
            diagnostic<<"{\"actor\":"<<actor_<<",\"mp\":"<<mp_before_<<",\"category_attempt\":"<<categories_<<",\"rows\":[";bool first=true;
            for(const auto& row:rows.rows){if(!first)diagnostic<<',';first=false;diagnostic<<"{\"id\":"<<row.key<<",\"disabled\":"<<(row.dimmed?"true":"false")<<'}';}
            diagnostic<<"],\"learned_costs\":[";first=true;for(const auto& [id,cost]:o.combat_magic_costs){if(!first)diagnostic<<',';first=false;diagnostic<<"["<<id<<','<<cost<<']';}diagnostic<<"]}";
            for(const auto& row:rows.rows)if(!row.dimmed){const auto cost=o.combat_magic_costs.find(row.key);
                if(cost!=o.combat_magic_costs.end()&&cost->second>0&&cost->second<=mp_before_){record_=row.key;cost_=cost->second;break;}}
            if(!record_){if(++categories_>=5)throw std::runtime_error("natural archive has no affordable learned Magic row across categories; see combat-magic-source.json");
                QueueSmokeKey(o.window,VK_RIGHT,205);due_=frame+2;return;}
            Uncommitted(o);capture(output/"combat-magic-selector.rgba");Select(o,true);stage_=Stage::cancelled;due_=frame+2;return;
        }
        if(stage_==Stage::cancelled){
            Uncommitted(o);if(!page_->Presented())throw std::runtime_error("cancelled Magic row click closed page");
            Select(o,false);stage_=Stage::target;due_=frame+2;return;
        }
        if(stage_==Stage::target){
            Uncommitted(o);if(!o.combat_target_actor)return;
            if(page_->Presented()||page_->Snapshot().document_open)throw std::runtime_error("Magic row confirmation retained selector document");
            capture(output/"combat-magic-target.rgba");QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=Stage::cancel_target;due_=frame+2;return;
        }
        if(stage_==Stage::cancel_target){
            Uncommitted(o);if(!view||!view->Presented()||!view->IsVisible("StaticControlPanel",true))return;
            if(o.combat_action_actor!=actor_)throw std::runtime_error("Magic target cancel changed source actor");
            Open(o);stage_=Stage::reopen;due_=frame+2;return;
        }
        if(stage_==Stage::reopen){
            Uncommitted(o);if(!page_->Presented())throw std::runtime_error("Magic selector did not reopen after target cancel");
            Select(o,false);stage_=Stage::confirm;due_=frame+2;return;
        }
        if(stage_==Stage::confirm){
            Uncommitted(o);if(!o.combat_target_actor)return;
            target_=o.combat_target_actor;const auto hp=o.combat_monster_hp.find(target_);
            if(hp==o.combat_monster_hp.end()||hp->second<=0)throw std::runtime_error("Magic target is not a living original Monster");
            hp_before_=hp->second;QueueSmokeKey(o.window,VK_RETURN,28);stage_=Stage::cast;due_=frame+2;return;
        }
        if(stage_==Stage::cast){
            const auto a=CombatPlayerAction(o,actor_);
            if(a.domain==ObservedCombatPlayerAction::Domain::magic&&a.task!=task_before_)task_=a.task;
            if(a.magic_casts>casts_before_+1u)throw std::runtime_error("one Magic input produced multiple casts");
            const auto hp=o.combat_monster_hp.find(target_);
            if(task_&&a.magic_casts==casts_before_+1u&&hp!=o.combat_monster_hp.end()&&hp->second<hp_before_){
                if(a.mp!=mp_before_-cost_)throw std::runtime_error("actual Magic MP deduction differs from source DB cost");
                if(!saw_cast_hint_)throw std::runtime_error("actual Magic never presented modern cast hint");
                hp_after_=hp->second;mp_after_=a.mp;casts_after_=a.magic_casts;capture(output/"combat-magic-hit.rgba");
                std::ofstream report(output/"combat-magic.json");
                report<<"{\"status\":\"passed\",\"selector_backend\":\"rmlui\",\"ordinary_pointer\":true,\"row_cancel_preserved\":true,\"target_cancel_preserved\":true,\"selector_reopened\":true,\"cast_hint_backend\":\"rmlui\",\"cast_hint_visible\":true,\"legacy_hint_layouts_absent\":true,\"actual_magic_domain\":true,\"learned_record\":"<<record_
                    <<",\"source_actor\":"<<actor_<<",\"target_actor\":"<<target_<<",\"replay_task\":"<<task_<<",\"source_db_cost\":"<<cost_<<",\"mp_before\":"<<mp_before_<<",\"mp_after\":"<<mp_after_
                    <<",\"casts_before\":"<<casts_before_<<",\"casts_after\":"<<casts_after_<<",\"hp_before\":"<<hp_before_<<",\"hp_after\":"<<hp_after_<<",\"complete_battle\":false,\"all_ui_migrated\":false}";
                report.close();if(!report)throw std::runtime_error("Magic command receipt");stage_=Stage::done;
            }
        }
    }
};
}
