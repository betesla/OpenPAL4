#include "native_scene_jump_smoke.h"
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <fstream>
#include <iomanip>
#include <algorithm>
namespace pal4::rmlui::test {
class NativeSceneJumpSmoke::Impl {
    enum class Stage {ready,walk,walk_release,aim,aim_release,held,launch,flight,settle};Stage stage_{};
    unsigned start_{},hold_{},actor_{},post_{};float progress_{},peak_y_{};
    std::array<float,3> initial_{};bool moved_{},landed_{};
    std::string world_,area_;unsigned story_{};
    static void Key(HWND window,bool down,unsigned key=VK_SPACE,unsigned scan=57u){
        if(!PostMessageW(window,down?WM_KEYDOWN:WM_KEYUP,key,(down?1u:0xc0000001u)|(scan<<16)))throw std::runtime_error("jump ordinary Space input");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
        const std::function<void(const std::filesystem::path&)>& capture){
        {std::ofstream p(output/"scene-jump-progress.json");p<<"{\"stage\":"<<unsigned(stage_)<<",\"state\":"<<o.game_state<<",\"display\":"<<o.jump_display<<",\"always\":"<<o.jump_always<<",\"preview\":"<<o.jump_preview<<",\"flight\":"<<o.jump_flight<<",\"busy\":"<<o.jump_busy<<",\"landed\":"<<o.jump_done<<",\"dummy\":"<<(o.jump_dummy?"true":"false")<<",\"progress_visible\":"<<(o.jump_progress_visible?"true":"false")<<",\"progress\":"<<o.jump_progress<<'}';}
        if(stage_==Stage::ready){
            if(!o.scene||o.game_state!=1||!o.player_scene_ready||!o.hud_ready||o.dialogue)return false;
            if(o.jump_display||o.jump_busy||o.jump_flight||o.jump_preview)throw std::runtime_error("source archive is not in an idle enabled jump region; see scene-jump-progress.json");
            const auto page=o.presentation->JumpHintProgress();if(!page||page->Presented()||page->Snapshot().document_open)throw std::runtime_error("source jump view not initially closed");
            actor_=o.jump_actor;initial_=o.jump_position;world_=o.world;area_=o.area;story_=o.story;start_=hold_=frame;
            // Source slot18 starts beside its real save point. Leave it through
            // normal movement; never clear an interaction or write a position.
            Key(o.window,true,'W',17u);stage_=Stage::walk;return false;
        }
        if(frame-start_>600u)throw std::runtime_error("bounded ordinary jump did not complete; see scene-jump-progress.json");
        if(!o.scene||o.game_state!=1||o.jump_actor!=actor_||o.world!=world_||o.area!=area_||o.story!=story_)throw std::runtime_error("jump source changed: state="+std::to_string(o.game_state)+" world="+o.world+"/"+world_+" area="+o.area+"/"+area_+" story="+std::to_string(o.story)+"/"+std::to_string(story_)+" actor="+std::to_string(o.jump_actor)+"/"+std::to_string(actor_));
        const auto page=o.presentation->JumpHintProgress();
        if(stage_==Stage::walk){if(frame-start_<60u)return false;Key(o.window,false,'W',17u);hold_=frame;stage_=Stage::walk_release;return false;}
        if(stage_==Stage::walk_release){
            if(frame-hold_<2u)return false;
            if(o.jump_position==initial_)throw std::runtime_error("ordinary movement did not leave the source save-point position");
            // Discrete movement A/D turns the actor itself; camera yaw alone
            // does not change this jump's model-forward direction.
            hold_=frame;Key(o.window,true,'D',32u);stage_=Stage::aim;return false;
        }
        if(stage_==Stage::aim){if(frame-hold_<84u)return false;Key(o.window,false,'D',32u);hold_=frame;stage_=Stage::aim_release;return false;}
        if(stage_==Stage::aim_release){if(frame-hold_<2u)return false;initial_=o.jump_position;peak_y_=initial_[1];hold_=frame;Key(o.window,true);stage_=Stage::held;return false;}
        if(stage_==Stage::held){
            if(o.jump_preview&&o.jump_progress_visible){
                if(!page->Presented()||!page->Snapshot().document_open)throw std::runtime_error("real held Space did not present modern progress");
                if(frame-hold_<30u){progress_=o.jump_progress;return false;}
                if(frame-hold_==30u)capture(output/"scene-jump-preview.rgba");
                if(!o.jump_dummy){if(frame-hold_>240u)throw std::runtime_error("original charged jump has no valid preview landing in the source direction");return false;}
                if(o.jump_progress<=progress_||o.jump_progress<=0)throw std::runtime_error("actual jump progress did not advance from held Space");
                progress_=o.jump_progress;capture(output/"scene-jump-preview.rgba");Key(o.window,false);stage_=Stage::launch;
            }else if(frame-hold_>60u)throw std::runtime_error("ordinary held Space did not enter real jump preview");
            return false;
        }
        if(stage_==Stage::launch){
            if(o.jump_flight&&o.jump_busy&&!o.jump_preview){
                if(o.jump_progress_visible||page->Snapshot().document_open||o.jump_dummy)throw std::runtime_error("jump launch retained preview/progress document");
                capture(output/"scene-jump-flight.rgba");stage_=Stage::flight;
            }return false;
        }
        moved_|=o.jump_position!=initial_;
        if(o.jump_position[1]>peak_y_){peak_y_=o.jump_position[1];if(stage_==Stage::flight&&peak_y_>initial_[1]+1.f)capture(output/"scene-jump-flight.rgba");}
        if(stage_==Stage::flight){
            if(o.jump_done){if(!moved_||peak_y_<=initial_[1]+1.f)throw std::runtime_error("jump landing had no actual airborne player movement");landed_=true;}
            if(landed_&&!o.jump_busy&&!o.jump_flight&&o.hud_ready){capture(output/"scene-jump-landed.rgba");stage_=Stage::settle;}
            return false;
        }
        if(o.jump_progress_visible||page->Snapshot().document_open||o.jump_busy||o.jump_flight)throw std::runtime_error("post-jump retained preview/flight state");
        if(++post_<30u)return false;
        std::ofstream r(output/"gameplay.json");r<<"{\"status\":\"passed\",\"scope\":\"original archive, ordinary held/released Space, real preview/progress/flight/landing\",\"menu_backend\":\"rmlui\",\"jump_progress_backend\":\"rmlui\",\"ordinary_keyboard_input\":true,\"actual_preview\":true,\"actual_flight\":true,\"actual_landing\":true,\"actual_player_movement\":true,\"progress_document_released\":true,\"preview_dummy_released\":true,\"source_scene_preserved\":true,\"progress_on_release\":"<<progress_<<",\"post_jump_frames\":"<<post_<<",\"frames\":"<<frame<<",\"actual_jump\":true,\"normal_navigation\":true,\"peak_height\":"<<peak_y_<<",\"start_position\":["<<initial_[0]<<','<<initial_[1]<<','<<initial_[2]<<"],\"end_position\":["<<o.jump_position[0]<<','<<o.jump_position[1]<<','<<o.jump_position[2]<<"],\"world\":"<<std::quoted(world_)<<",\"area\":"<<std::quoted(area_)<<",\"story\":"<<story_<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";
        r.close();if(!r)throw std::runtime_error("jump receipt write");return true;
    }
};
NativeSceneJumpSmoke::NativeSceneJumpSmoke():impl_(std::make_unique<Impl>()){}
NativeSceneJumpSmoke::~NativeSceneJumpSmoke()=default;
bool NativeSceneJumpSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,output,capture);}
}
