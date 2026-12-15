#pragma once
#include "native_smoke_observation.h"
#include "native_combat_magic_smoke.h"
#include "native_combat_property_smoke.h"
#include "native_combat_stunt_smoke.h"
#include "ui/game/control_page_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <algorithm>
#include <cmath>
namespace pal4::rmlui::test {
class NativeCombatActionSmoke final {
    std::filesystem::path output_;unsigned stage_{},due_{},before_{};
    bool round_trip_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_RETURN",nullptr,0)>0;
    bool attack_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_ATTACK",nullptr,0)>0;
    bool magic_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_MAGIC",nullptr,0)>0;
    NativeCombatMagicSmoke magic_;
    bool property_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_PROPERTY",nullptr,0)>0;
    NativeCombatPropertySmoke property_;
    bool stunt_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_STUNT",nullptr,0)>0;
    NativeCombatStuntSmoke stunt_;
    unsigned attack_actor_{},attack_task_{},attack_before_{};bool target_cancelled_{},target_confirmed_{},attack_damage_{};
    unsigned attack_target_{};int target_hp_before_{},target_hp_after_{};
    unsigned returns_before_{},defend_peak_{},flee_peak_{},flee_clicks_{},post_frames_{};
    std::string world_,area_;unsigned story_{};
    std::array<float,2> hover_point_{};std::string hover_text_;bool hover_verified_{};
    std::shared_ptr<portable::ControlPageView> observed_main_,observed_role_;
    unsigned role_checks_{},role_observation_defends_{};bool role_changed_{};std::map<unsigned,std::array<int,3>> last_role_stats_;
    unsigned output_stage_{};bool output_verified_{};std::shared_ptr<portable::ControlPageView> observed_output_;
    bool output_drag_requested_{},output_drag_verified_{};std::array<float,4> output_frame_before_{},output_frame_after_{};
    bool selectors_requested_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_SELECTORS",nullptr,0)>0,selectors_verified_{};
    unsigned selector_kind_{},selector_stage_{},selector_opened_{},selector_skipped_{},selector_row_count_{};
    std::map<unsigned,unsigned> selector_inventory_;
    std::array<std::shared_ptr<portable::ControlPageView>,3> observed_selectors_;
    void VerifyRole(const NativeSmokeObservation& o){
        const auto role=o.presentation->CombatRole();if(!role||!role->Presented())return;
        if(o.combat_role_stats.empty())throw std::runtime_error("Role source actor stats were not observed");const auto values=role->Snapshot();const std::array<const char*,3> stats{"StaticRoleHp","StaticRoleMp","StaticRoleRage"};
        for(const auto& [slot,expected]:o.combat_role_stats)for(unsigned stat=0;stat<3;++stat){const auto& c=values.controls.at(std::string(stats[stat])+std::to_string(slot+1));if(c.text!=std::to_string(expected[stat])||c.bitmap_font!="fonts/Figures5.font")throw std::runtime_error("actual Role values or original bitmap font missing");}
        if(!last_role_stats_.empty()&&last_role_stats_!=o.combat_role_stats)role_changed_=true;last_role_stats_=o.combat_role_stats;++role_checks_;
    }
public:
    explicit NativeCombatActionSmoke(std::filesystem::path p):output_(std::move(p)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        if(stage_&&o.game_state==3)VerifyRole(o);
        if(frame<due_)return false;
        if(world_.empty()&&o.scene&&o.game_state==1){world_=o.world;area_=o.area;story_=o.story;returns_before_=o.combat_scene_returns;}
        defend_peak_=std::max(defend_peak_,o.combat_defend_tasks);flee_peak_=std::max(flee_peak_,o.combat_flee_tasks);
        if(round_trip_&&frame%60u==0u){std::ofstream progress(output_/"combat-return-progress.json");progress<<"{\"stage\":"<<stage_<<",\"game_state\":"<<o.game_state<<",\"combat_state\":"<<o.combat_state<<",\"defend_tasks\":"<<o.combat_defend_tasks<<",\"flee_tasks\":"<<o.combat_flee_tasks<<",\"returns\":"<<o.combat_scene_returns<<",\"flee_clicks\":"<<flee_clicks_<<'}';}
        if(o.presentation->TutorialVisible()){QueueSmokeKey(o.window,VK_ESCAPE,1);due_=frame+2;return false;}
        const auto view=o.presentation->CombatAction();
        const auto main=o.presentation->CombatMain();
        const auto action=[&](unsigned actor){for(const auto& a:o.combat_player_actions)if(a.actor==actor)return a;return ObservedCombatPlayerAction{};};
        const auto attack=action(attack_actor_);

        if(stage_==0&&selector_stage_==0&&(o.game_state!=3||!view||!view->Presented()||!view->IsVisible("StaticControlPanel",true)||!view->IsEnabled("BtnDefend")))return false;
        if(stage_==0&&!output_verified_){
            const auto role=o.presentation->CombatRole(),output=o.presentation->CombatEventOutput();
            if(!role||!output)throw std::runtime_error("actual Role output service/view missing");
            const auto blood_click=[&](bool cancel){const auto r=role->Rectangle("ImageHp1");bool found{};
                for(int y=int(r[1])+1;y<r[1]+r[3]&&!found;++y)for(int x=int(r[0])+1;x<r[0]+r[2];++x)if(role->HitControl(float(x),float(y))=="ImageHp1"){
                    for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)PostMessageW(o.window,WM_CANCELMODE,0,0);if(!PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x,y)))throw std::runtime_error("Role output pointer");}found=true;break;}
                if(!found)throw std::runtime_error("actual Role health bar pointer source");due_=frame+2;
            };
            if(output_stage_==0){blood_click(true);output_stage_=1;return false;}
            if(output_stage_==1){if(output->Presented())throw std::runtime_error("cancel opened output");blood_click(false);output_stage_=2;return false;}
            if(output_stage_==2||output_stage_==4){
                if(!output->Presented())throw std::runtime_error("actual Role click did not open output");observed_output_=output;
                if(output_stage_==2&&!output_drag_requested_){
                    capture(output_/"combat-event-output.rgba");output_frame_before_=output->Rectangle("WinCombatEventOutput");
                    const int x=int(output_frame_before_[0]+output_frame_before_[2]/2),y=int(output_frame_before_[1]+10);
                    for(const auto [message,dx,dy]:std::array<std::array<unsigned,3>,4>{{{WM_MOUSEMOVE,0,0},{WM_LBUTTONDOWN,0,0},{WM_MOUSEMOVE,60,40},{WM_LBUTTONUP,60,40}}})
                        if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x+int(dx),y+int(dy))))throw std::runtime_error("actual output titlebar pointer");
                    output_drag_requested_=true;due_=frame+2;return false;
                }
                if(output_stage_==2){
                    output_frame_after_=output->Rectangle("WinCombatEventOutput");
                    if(std::abs(output_frame_after_[0]-output_frame_before_[0]-60)>.1f||std::abs(output_frame_after_[1]-output_frame_before_[1]-40)>.1f)throw std::runtime_error("actual output titlebar did not move with original source displacement");
                    output_drag_verified_=true;capture(output_/"combat-event-output-drag.rgba");
                }else if(!output_drag_verified_||output->Rectangle("WinCombatEventOutput")!=output_frame_after_)throw std::runtime_error("actual output reopen lost frame position");
                QueueSmokeKey(o.window,VK_ESCAPE,1);due_=frame+2;++output_stage_;return false;
            }
            if(output_stage_==3){if(output->Presented()||output->Snapshot().document_open)throw std::runtime_error("output close retained document");blood_click(false);output_stage_=4;return false;}
            if(output_stage_==5){if(output->Presented()||output->Snapshot().document_open)throw std::runtime_error("output reopen cleanup");output_verified_=true;}
        }
        const auto click=[&](const char* name,bool cancel){const auto r=view->Rectangle(name);int x{},y{};bool hit{};
            for(int py=int(r[1])+1;py<r[1]+r[3]&&!hit;++py)for(int px=int(r[0])+1;px<r[0]+r[2];++px)if(view->HitControl(float(px),float(py))==name){x=px;y=py;hit=true;break;}
            if(!hit)throw std::runtime_error("actual combat defend source hit");
            for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP&&!PostMessageW(o.window,WM_CANCELMODE,0,0))throw std::runtime_error("combat cancel input");if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x,y)))throw std::runtime_error("combat ordinary pointer");}due_=frame+2;
        };
        if(stage_==0&&selectors_requested_&&!selectors_verified_){
            if(selector_kind_==3){if(!(selector_opened_&2u))throw std::runtime_error("natural Property selector was not exercised");selectors_verified_=true;}
            else{
                const char* buttons[]{"BtnMagic","BtnArticle","BtnStunt"};
                const auto page=selector_kind_==0?o.presentation->CombatMagicSelector():selector_kind_==1?o.presentation->CombatPropertySelector():o.presentation->CombatStuntSelector();
                if(!page)throw std::runtime_error("combat selector modern factory missing");
                if(selector_stage_==0){if(!view->IsEnabled(buttons[selector_kind_])){selector_skipped_|=1u<<selector_kind_;++selector_kind_;return false;}selector_inventory_=o.combat_inventory;click(buttons[selector_kind_],false);selector_stage_=1;return false;}
                if(selector_stage_==1){if(!page->Presented()||!o.combat_selectors_legacy_hidden)throw std::runtime_error("natural selector did not replace legacy presentation");observed_selectors_[selector_kind_]=page;
                    const auto rows=page->ListSnapshot("List");selector_row_count_=unsigned(rows.rows.size());
                    for(const auto& row:rows.rows){if(row.cells.size()!=2)throw std::runtime_error("natural selector columns");if(selector_kind_==1){if(row.cells[1].text!=std::to_string(o.combat_inventory.at(row.key)))throw std::runtime_error("natural Property count differs from real inventory");}
                        else{const auto& learned=selector_kind_==0?o.combat_learned_magic:o.combat_learned_stunts;if(std::find(learned.begin(),learned.end(),row.key)==learned.end())throw std::runtime_error("selector displayed unlearned actual skill");}}
                    capture(output_/((std::string("combat-selector-")+std::to_string(selector_kind_))+".rgba"));QueueSmokeKey(o.window,VK_DOWN,208);due_=frame+2;selector_stage_=2;return false;
                }
                if(selector_stage_==2){if(!page->Presented()||page->ListSnapshot("List").hover!=(selector_row_count_?int(std::min(1u,selector_row_count_-1)):-1))throw std::runtime_error("natural selector keyboard hover did not use original controller");QueueSmokeKey(o.window,VK_ESCAPE,1);due_=frame+2;selector_stage_=3;return false;}
                if(selector_stage_==3){if(page->Presented()||page->Snapshot().document_open||o.combat_inventory!=selector_inventory_)throw std::runtime_error("selector Escape retained document or changed inventory");click(buttons[selector_kind_],false);selector_stage_=4;return false;}
                if(selector_stage_==4){if(!page->Presented())throw std::runtime_error("natural selector reopen");const auto r=page->Rectangle("Root");const auto point=MAKELPARAM(int(r[0]+5),int(r[1]+5));for(unsigned m:{WM_MOUSEMOVE,WM_RBUTTONDOWN,WM_RBUTTONUP})if(!PostMessageW(o.window,m,m==WM_RBUTTONDOWN?MK_RBUTTON:0,point))throw std::runtime_error("selector context input");due_=frame+2;selector_stage_=5;return false;}
                if(selector_stage_==5){if(page->Presented()||page->Snapshot().document_open||o.combat_inventory!=selector_inventory_)throw std::runtime_error("natural selector context close or inventory preservation");selector_opened_|=1u<<selector_kind_;++selector_kind_;selector_stage_=0;return false;}
            }
        }
        if(stage_==0){if(!main||!main->Presented()||!o.combat_main_legacy_hidden)throw std::runtime_error("actual combat Main view missing or legacy visible");if(!o.combat_action_legacy_hidden)throw std::runtime_error("actual combat old Action root visible");const auto role=o.presentation->CombatRole();if(!role||!role->Presented()||!o.combat_role_legacy_hidden)throw std::runtime_error("actual combat Role view missing or legacy visible");
            VerifyRole(o);
            observed_role_=role;observed_main_=main;before_=o.combat_defend_tasks;capture(output_/"combat-action.rgba");click("BtnDefend",true);stage_=1;}
        else if(stage_==1){if(o.game_state!=3||o.combat_defend_tasks!=before_||!view->Presented()||!view->IsVisible("StaticControlPanel",true))throw std::runtime_error("cancelled actual defend: state="+std::to_string(o.game_state)+", tasks="+std::to_string(o.combat_defend_tasks)+", before="+std::to_string(before_)+", presented="+std::to_string(view->Presented())+", panel="+std::to_string(view->IsVisible("StaticControlPanel",true)));click("BtnDefend",false);stage_=2;}
        else if(stage_==2&&o.combat_defend_tasks>before_){capture(output_/"combat-defend.rgba");if(round_trip_){stage_=3;return false;}std::ofstream receipt(output_/"gameplay.json");receipt<<"{\"status\":\"passed\",\"scope\":\"natural encounter, modern Action pointer cancel and real Defend task creation\",\"menu_backend\":\"rmlui\",\"action_backend\":\"rmlui\",\"ordinary_pointer\":true,\"cancel_preserved\":true,\"actual_defend_task\":true,\"legacy_action_hidden\":true,\"main_backend\":\"rmlui\",\"legacy_main_hidden\":true,\"defend_tasks\":"<<o.combat_defend_tasks<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"complete_battle\":false,\"full_game_teardown\":false}";receipt.close();if(!receipt)throw std::runtime_error("combat action receipt");return true;}

        if(round_trip_&&attack_mode_){
            if(stage_==4&&o.combat_target_actor){
                if(attack.domain==ObservedCombatPlayerAction::Domain::attack&&attack.task!=attack_before_)throw std::runtime_error("attack committed before target confirmation");
                if(!o.combat_hover_point||o.combat_hover_text.empty())throw std::runtime_error("actual monster has no observed ordinary hover point/text");
                hover_point_=*o.combat_hover_point;hover_text_=o.combat_hover_text;
                if(!PostMessageW(o.window,WM_MOUSEMOVE,0,MAKELPARAM(799,599)))throw std::runtime_error("combat blank hover input");
                due_=frame+24;stage_=10;return false;
            }
            if(stage_==10){
                if(!main||!main->Presented()||main->IsVisible("PanelMonsterInfo",true))throw std::runtime_error("blank combat hover did not hide Main tooltip");
                if(!PostMessageW(o.window,WM_MOUSEMOVE,0,MAKELPARAM(int(hover_point_[0]),int(hover_point_[1]))))throw std::runtime_error("combat monster hover input");
                due_=frame+24;stage_=11;return false;
            }
            if(stage_==11){
                if(!main||!main->Presented()||!main->IsVisible("PanelMonsterInfo",true))throw std::runtime_error("ordinary monster hover did not show Main tooltip");
                const auto snapshot=main->Snapshot();const auto edit=snapshot.controls.find("EditMonsterInfo");
                if(edit==snapshot.controls.end()||!edit->second.text||!edit->second.text->starts_with(hover_text_))throw std::runtime_error("ordinary monster hover did not publish actual actor text");
                capture(output_/"combat-main-hover.rgba");
                if(!PostMessageW(o.window,WM_MOUSEMOVE,0,MAKELPARAM(799,599)))throw std::runtime_error("combat hover leave input");
                due_=frame+24;stage_=12;return false;
            }
            if(stage_==12){
                if(!main||main->IsVisible("PanelMonsterInfo",true))throw std::runtime_error("combat hover leave retained Main tooltip");
                hover_verified_=true;
                capture(output_/"combat-target.rgba");QueueSmokeKey(o.window,VK_ESCAPE,1);due_=frame+2;stage_=5;return false;
            }
            if(stage_==5&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)){
                if(attack.task!=attack_before_||o.combat_action_actor!=attack_actor_)throw std::runtime_error("target cancel changed original Player/replay task");
                target_cancelled_=true;click("BtnAttack",false);stage_=6;return false;
            }
            if(stage_==6&&o.combat_target_actor){
                attack_target_=o.combat_target_actor;const auto hp=o.combat_monster_hp.find(attack_target_);
                if(hp==o.combat_monster_hp.end()||hp->second<=0)throw std::runtime_error("actual attack target must be a live original Monster");
                target_hp_before_=hp->second;
                QueueSmokeKey(o.window,VK_RETURN,28);target_confirmed_=true;due_=frame+2;stage_=7;return false;}
            if(stage_==7&&attack.domain==ObservedCombatPlayerAction::Domain::attack&&attack.task!=attack_before_){
                attack_task_=attack.task;capture(output_/"combat-attack.rgba");stage_=8;return false;
            }
        }
        if(attack_mode_&&stage_==8){const auto hp=o.combat_monster_hp.find(attack_target_);
            if(hp!=o.combat_monster_hp.end()&&hp->second<target_hp_before_){target_hp_after_=hp->second;attack_damage_=true;capture(output_/"combat-attack-hit.rgba");stage_=3;return false;}}
        if(round_trip_&&stage_==3){
            if(magic_mode_&&!magic_.Complete()){magic_.Observe(o,frame,output_,capture);return false;}
            if(property_mode_&&!property_.Complete()){property_.Observe(o,frame,output_,capture);return false;}
            if(stunt_mode_&&!stunt_.Complete()){stunt_.Observe(o,frame,output_,capture);return false;}
            if(o.combat_scene_returns>returns_before_&&o.scene&&o.game_state==1){
                if(magic_mode_&&!magic_.Released())throw std::runtime_error("Magic selector document retained after Scene return");
                if(property_mode_&&!property_.Released())throw std::runtime_error("Property selector document retained after Scene return");
                if(stunt_mode_&&!stunt_.Released())throw std::runtime_error("Stunt selector document retained after Scene return");
                if(!flee_clicks_||!flee_peak_||(attack_mode_&&(!attack_task_||!target_cancelled_||!target_confirmed_||!attack_damage_)))throw std::runtime_error("combat returned without observed actual Flee task");
                if(o.world!=world_||o.area!=area_||o.story!=story_||!o.player_scene_ready||o.combat_defend_tasks||o.combat_flee_tasks||(view&&view->Snapshot().document_open))throw std::runtime_error("combat return did not restore source Scene/actor and release action owners");
                if(!observed_main_||observed_main_->Snapshot().document_open||observed_main_->Presented()||o.combat_role_visible||!observed_role_||observed_role_->Snapshot().document_open||observed_role_->Presented())throw std::runtime_error("combat return retained Main/Role document or visible legacy Role: main_open="+std::to_string(observed_main_&&observed_main_->Snapshot().document_open)+", role_open="+std::to_string(observed_role_&&observed_role_->Snapshot().document_open)+", role_presented="+std::to_string(observed_role_&&observed_role_->Presented())+", legacy_role="+std::to_string(o.combat_role_visible));
                if(!role_changed_||role_checks_<2)throw std::runtime_error("Role live stat refresh was not observed");
                if(!output_verified_||!observed_output_||observed_output_->Snapshot().document_open)throw std::runtime_error("output retained after Scene return");if(++post_frames_<30)return false;
                for(const auto& selector:observed_selectors_)if(selector&&selector->Snapshot().document_open)throw std::runtime_error("selector document retained after Scene return");
                capture(output_/"combat-return.rgba");std::ofstream report(output_/"gameplay.json");
                report<<"{\"status\":\"passed\",\"scope\":\"natural encounter, selected Action commands and original Scene return\",\"menu_backend\":\"rmlui\",\"action_backend\":\"rmlui\",\"ordinary_pointer\":true,\"cancel_preserved\":true,\"actual_defend_task\":true,\"actual_flee_task\":true,\"actual_scene_return\":true,\"action_document_released\":true,\"main_document_released\":true,\"role_backend\":\"rmlui\",\"role_values_verified\":true,\"role_game_click_consumers\":false,\"combat_selector_navigation\":"<<(selectors_verified_?"true":"false")<<",\"combat_selector_opened_mask\":"<<selector_opened_<<",\"combat_selector_skipped_mask\":"<<selector_skipped_<<",\"role_output_toggle\":true,\"role_output_document_released\":true,\"role_document_released\":true,\"legacy_role_hidden\":true,\"legacy_role_hidden_after_return\":true,\"actor_scene_restored\":true,\"legacy_action_hidden\":true,\"main_backend\":\"rmlui\",\"legacy_main_hidden\":true,\"defend_tasks\":"<<defend_peak_<<",\"flee_tasks\":"<<flee_peak_<<",\"flee_clicks\":"<<flee_clicks_<<",\"actual_attack_damage\":"<<(attack_damage_?"true":"false")<<",\"target_hp_before\":"<<target_hp_before_<<",\"target_hp_after\":"<<target_hp_after_<<",\"actual_player_attack\":"<<(attack_task_?"true":"false")<<",\"target_cancelled\":"<<(target_cancelled_?"true":"false")<<",\"target_confirmed\":"<<(target_confirmed_?"true":"false")<<",\"post_return_scene_frames\":"<<post_frames_<<",\"frames\":"<<frame<<",\"role_value_checks\":"<<role_checks_<<",\"role_observation_defends\":"<<role_observation_defends_<<",\"role_stat_refresh_verified\":"<<(role_changed_?"true":"false")<<",\"main_hover_verified\":"<<(hover_verified_?"true":"false")<<",\"complete_battle\":false,\"all_ui_migrated\":false,\"full_game_teardown\":false}";
                report.close();if(!report)throw std::runtime_error("combat return receipt");return true;
            }
            if(attack_mode_&&!attack_task_&&o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)&&view->IsEnabled("BtnAttack")){
                attack_actor_=o.combat_action_actor;if(!attack_actor_)throw std::runtime_error("actual Action context has no Player");attack_before_=action(attack_actor_).task;
                click("BtnAttack",false);stage_=4;return false;
            }
            if(o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)&&view->IsEnabled("BtnFlee")){
                if(!role_changed_){
                    if(!view->IsEnabled("BtnDefend"))return false;
                    if(role_observation_defends_>=6){
                        std::ofstream diagnostic(output_/"combat-role-observation-failure.json");
                        diagnostic<<"{\"frame\":"<<frame<<",\"role_checks\":"<<role_checks_<<",\"role_presented\":"<<(observed_role_&&observed_role_->Presented()?"true":"false")
                            <<",\"defend_commands\":"<<role_observation_defends_<<",\"active_defend_tasks\":"<<o.combat_defend_tasks<<",\"action_actor\":"<<o.combat_action_actor
                            <<",\"game_state\":"<<o.game_state<<",\"combat_state\":"<<o.combat_state<<",\"actors\":[";
                        bool first=true;for(const auto& a:o.combat_player_actions){if(!first)diagnostic<<',';first=false;diagnostic<<"{\"actor\":"<<a.actor<<",\"slot\":"<<a.slot<<",\"task\":"<<a.task<<",\"domain\":"<<static_cast<unsigned>(a.domain)<<",\"hp\":"<<a.hp<<",\"mp\":"<<a.mp<<",\"sp\":"<<a.sp<<'}';}
                        diagnostic<<"],\"role_stats\":[";first=true;for(const auto& [slot,stats]:o.combat_role_stats){if(!first)diagnostic<<',';first=false;diagnostic<<'['<<slot<<','<<stats[0]<<','<<stats[1]<<','<<stats[2]<<']';}
                        diagnostic<<"]}";diagnostic.close();if(!diagnostic)throw std::runtime_error("Role observation failure diagnostic unavailable");
                        throw std::runtime_error("bounded original Defend turns did not exercise a Role stat change");
                    }
                    click("BtnDefend",false);++role_observation_defends_;due_=frame+12;return false;
                }
                if(!flee_clicks_)capture(output_/"combat-flee.rgba");click("BtnFlee",false);++flee_clicks_;due_=frame+12;
            }
        }
        return false;
    }
};
}
