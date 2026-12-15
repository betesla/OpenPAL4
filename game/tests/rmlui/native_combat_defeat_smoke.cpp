#include "native_combat_defeat_smoke.h"
#include "native_combat_command_input.h"
#include "native_caption_observation.h"
#include "ui/game/draw_overlay_view.h"
#include "ui/game/slot_list_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
namespace pal4::rmlui::test {
// Only ordinary Defend/menu input. Outcome, delayed banner, GameOver timer,
// actor teardown and archive restoration remain in their original services.
class NativeCombatDefeatSmoke::Impl final {
    unsigned stage_{},due_{},commands_{},tasks_{},source_{},previous_task_{},post_frames_{},menu_frames_{};
    bool started_{},banner_{},game_over_{};unsigned draws_{},loading_before_{};
    std::uint64_t caption_draws_{};
    std::string world_,area_;unsigned story_{};
    std::array<std::uint64_t,3> energy_{};
    std::shared_ptr<portable::ControlPageView> main_,role_,action_,ending_;
    static void Closed(const std::shared_ptr<portable::ControlPageView>& page){
        if(page&&(page->Presented()||page->Snapshot().document_open))throw std::runtime_error("defeat retained combat document");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(frame%120u==0){
            const auto action=o.presentation->CombatAction();
            std::ofstream p(output/"combat-defeat-progress.json");
            p<<"{\"stage\":"<<stage_<<",\"state\":"<<o.game_state<<",\"combat_state\":"<<o.combat_state
             <<",\"commands\":"<<commands_<<",\"tasks\":"<<tasks_<<",\"game_over_draws\":"<<o.game_over_draws
             <<",\"mode\":"<<o.combat_mode<<",\"automatic_setting\":"<<o.combat_setting
             <<",\"world_loaded\":"<<o.combat_world_loaded<<",\"player_roster\":"<<o.combat_player_roster_size
             <<",\"monster_roster\":"<<o.combat_monster_roster_size<<",\"action_presented\":"<<bool(action&&action->Presented())
             <<",\"panel_visible\":"<<bool(action&&action->Presented()&&action->IsVisible("StaticControlPanel",true))
             <<",\"entry_waiting\":"<<o.combat_entry_waiting<<",\"prompt_order\":"<<o.presentation->ActivePromptOrder()<<'}';
        }
        if(world_.empty()&&o.scene&&o.game_state==1){world_=o.world;area_=o.area;story_=o.story;}
        const auto view=o.presentation->CombatAction();
        if(!started_&&o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)){
            if(world_.empty()||!o.combat_overlay_view_selected||!o.combat_action_legacy_hidden||!o.combat_main_legacy_hidden||!o.combat_role_legacy_hidden)throw std::runtime_error("defeat requires actual modern battle owners");
            started_=true;main_=o.presentation->CombatMain();role_=o.presentation->CombatRole();action_=view;ending_=o.presentation->CombatEnding();
            capture(output/"combat-defeat-initial.rgba");
        }
        if(started_&&!banner_){const auto overlay=o.presentation->DrawOverlay()->Snapshot();
            if(overlay.rendered_images.contains("zi0/zhangdoushibai"))throw std::runtime_error("defeat rendered the retired word image");
            if(CaptionRenderCount(overlay,UiOverlayCaption::Kind::combat_defeat)){banner_=true;capture(output/"combat-defeat-banner.rgba");}
        }
        if(o.game_state==7){
            if(!started_||!banner_||!tasks_||o.combat_player_roster_size||o.combat_monster_roster_size)throw std::runtime_error("GameOver did not follow natural defeat and actor cleanup");
            for(const auto& page:{main_,role_,action_,ending_})Closed(page);
            if(!o.game_over_entered||!o.game_over_texture)throw std::runtime_error("GameOver original texture/state missing");
            if(o.game_over_draws>0&&(!o.game_over_caption_draws||o.game_over_image_draws||o.game_over_caption_pending))throw std::runtime_error("GameOver did not render and clear its dedicated live caption batch");
            caption_draws_=o.game_over_caption_draws;
            if(!game_over_&&o.game_over_draws>0){game_over_=true;capture(output/"combat-game-over.rgba");}
            draws_=o.game_over_draws;energy_=o.game_over_energy;stage_=2;return false;
        }
        if(frame<due_)return false;
        if(!started_&&SelectNormalCombatIfRequested(o)){due_=frame+2;return false;}
        if(o.presentation->TutorialVisible()){QueueSmokeKey(o.window,VK_ESCAPE,1);due_=frame+2;return false;}
        if(stage_==0&&started_&&o.game_state==3&&view&&view->Presented()&&view->IsVisible("StaticControlPanel",true)&&view->IsEnabled("BtnDefend")){
            if(++commands_>150)throw std::runtime_error("bounded ordinary defense did not reach natural defeat");
            source_=o.combat_action_actor;previous_task_=CombatPlayerAction(o,source_).task;
            CombatControlClick(o,*view,"BtnDefend");stage_=1;due_=frame+2;return false;
        }
        if(stage_==1&&o.game_state==3){for(const auto& a:o.combat_player_actions)if(a.actor==source_&&a.task!=previous_task_&&a.domain==ObservedCombatPlayerAction::Domain::defend){++tasks_;stage_=0;break;}return false;}
        if(stage_==2&&o.menu&&o.game_state==0){
            if(!game_over_||o.game_over_entered||o.game_over_texture||draws_<200||!energy_[2]||!(energy_[0]>energy_[1]&&energy_[1]>energy_[2]))throw std::runtime_error("GameOver fade/Leave did not complete");
            if(!o.presentation->DrawOverlay()->Snapshot().pending.empty())throw std::runtime_error("defeat retained overlay batch");
            for(unsigned i=0;i<6;++i)Closed(o.presentation->CombatHint(i));
            // Entry publishes visibility before the first Logo draw. Allow its
            // original fade/render loop to run before inspecting the menu.
            if(++menu_frames_<90)return false;
            capture(output/"combat-defeat-menu.rgba");
            // The same menu owner retains its last Load selection across
            // SuspendUi/ResumeUi. An extra Down would select Exit.
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=3;due_=frame+2;return false;
        }
        if(stage_==3&&o.presentation->LoadListVisible()){
            for(unsigned i=0;i<9;++i){QueueSmokeKey(o.window,VK_LEFT,203);QueueSmokeKey(o.window,VK_UP,200);}stage_=4;due_=frame+2;return false;
        }
        if(stage_==4&&o.presentation->LoadListVisible()){
            const auto list=o.presentation->LoadList();if(!list||list->Snapshot().page||list->Snapshot().hover)throw std::runtime_error("post-defeat archive slot selection");
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=5;due_=frame+2;return false;
        }
        if(stage_==5&&o.presentation->ActivePromptOrder()){QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=6;due_=frame+2;return false;}
        if(stage_==6&&o.presentation->LoadListVisible()&&!o.presentation->ActivePromptOrder()){
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=7;due_=frame+2;return false;
        }
        if(stage_==7&&o.presentation->ActivePromptOrder()){
            loading_before_=o.loading_frames;QueueSmokeKey(o.window,VK_RETURN,28);stage_=8;due_=frame+2;return false;
        }
        if(stage_==8&&o.scene&&o.game_state==1&&o.archive_ready&&o.player_scene_ready&&!o.loading){
            if(o.world!=world_||o.area!=area_||o.story!=story_||o.loaded_slot!=0||o.loading_frames<=loading_before_||o.presentation->LoadListVisible()||o.presentation->ActivePromptOrder())throw std::runtime_error("post-defeat actual archive restoration differs");
            if(++post_frames_<30)return false;capture(output/"combat-defeat-reloaded.rgba");
            std::ofstream r(output/"gameplay.json");
            r<<"{\"status\":\"passed\",\"scope\":\"natural defeat, modern banner, original GameOver fade, RmlUi menu and actual reload\",\"menu_backend\":\"rmlui\",\"console_overlay_backend\":\"rmlui\",\"game_over_backend\":\"rmlui_live_caption\",\"game_over_live_text\":true,\"retired_game_over_image_absent\":true,\"ordinary_defend_input\":true,\"defeat_overlay_rendered\":true,\"actual_game_over\":true,\"actual_logo_return\":true,\"combat_documents_released\":true,\"actor_rosters_cleared\":true,\"overlay_batches_cleared\":true,\"reload_cancel_confirm\":true,\"actual_archive_restore\":true,\"game_over_texture_view_released\":true,\"game_over_caption_draws\":"<<caption_draws_<<",\"game_over_draws\":"<<draws_<<",\"game_over_gpu_energy\":["<<energy_[0]<<','<<energy_[1]<<','<<energy_[2]<<"],\"defend_commands\":"<<commands_<<",\"actual_defend_tasks\":"<<tasks_<<",\"post_reload_scene_frames\":"<<post_frames_<<",\"post_logo_frames\":"<<menu_frames_<<",\"frames\":"<<frame<<",\"all_battle_branches\":false,\"all_ui_migrated\":false,\"full_game_teardown\":false}";
            r.close();if(!r)throw std::runtime_error("defeat receipt write");return true;
        }
        return false;
    }
};
NativeCombatDefeatSmoke::NativeCombatDefeatSmoke():impl_(std::make_unique<Impl>()){}
NativeCombatDefeatSmoke::~NativeCombatDefeatSmoke()=default;
bool NativeCombatDefeatSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
    const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,output,capture);}
}
