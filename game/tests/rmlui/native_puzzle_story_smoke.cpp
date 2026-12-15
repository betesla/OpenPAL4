#include "native_puzzle_story_smoke.h"
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace pal4::rmlui::test {
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Step {unsigned property;int x,y;unsigned key;};
// Offline input plan from source ui_property_grid.cpp:kPuzzleEd. Expected
// coordinates verify actual accepted moves; this never computes game results.
constexpr std::array<Step,19> plan{{
    {9,2,4,VK_DOWN},{6,3,3,VK_DOWN},{5,2,2,VK_RIGHT},{8,1,3,VK_RIGHT},
    {4,0,3,VK_DOWN},{2,0,2,VK_DOWN},{7,0,1,VK_DOWN},{1,0,0,VK_LEFT},
    {3,2,0,VK_UP},{5,2,1,VK_UP},{2,1,2,VK_RIGHT},{7,0,2,VK_DOWN},
    {6,3,2,VK_UP},{8,2,3,VK_RIGHT},{4,1,3,VK_RIGHT},{7,0,3,VK_DOWN},
    {7,0,4,VK_DOWN},{7,1,4,VK_RIGHT},{7,1,5,VK_DOWN}
}};
void Pointer(HWND window,float x,float y){
    const auto point=MAKELPARAM(short(std::lround(x)),short(std::lround(y)));
    Check(PostMessageW(window,WM_MOUSEMOVE,0,point)&&PostMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,point)&&
          PostMessageW(window,WM_LBUTTONUP,0,point),"puzzle story ordinary pointer input");
}
}
class NativePuzzleStorySmoke::Impl {
    enum class Stage {ready,enter_cancel,cancelled,reenter,select,move,verify,result,returned,settle};
    Stage stage_{};unsigned start_{},due_{},move_{},success_frame_{},context_{},checks_{},settled_{};
    bool captured_{},space_held_{};
    std::vector<NativeSmokeObservation::PuzzleTile> before_;
    std::vector<unsigned> frozen_;
    std::array<int,48> globals_{};
    std::array<std::array<float,3>,2> machines_{};
    static bool Active(const NativeSmokeObservation& o){return o.game_state==8&&o.presentation->Puzzle()&&o.presentation->Puzzle()->Presented();}
    void Space(HWND window,unsigned frame){
        Check(PostMessageW(window,WM_KEYDOWN,VK_SPACE,1u|(57u<<16)),"story mechanism ordinary Space down");
        space_held_=true;due_=frame+5u;
    }
    void CheckActive(const NativeSmokeObservation& o)const{
        Check(Active(o)&&o.puzzle_story_wait&&o.puzzle_story_event_suspended&&o.puzzle_story_context==context_&&
              o.puzzle_story_function=="func7004"&&o.puzzle_story_legacy_absent,"original func7004 must own suspended modern puzzle");
        Check(o.puzzle_story_mechanism==0&&o.puzzle_story_wall&&o.puzzle_story_frozen==frozen_&&o.puzzle_story_globals==globals_,"puzzle must freeze original actor/world/globals and preserve unsolved machinery");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        {std::ofstream p(output/"puzzle-story-progress.json");p<<"{\"stage\":"<<unsigned(stage_)<<",\"frame\":"<<frame
          <<",\"state\":"<<o.game_state<<",\"area\":"<<std::quoted(o.area)<<",\"maze_var6\":"<<o.puzzle_story_mechanism
          <<",\"wall\":"<<o.puzzle_story_wall<<",\"wait\":"<<o.puzzle_story_wait<<",\"function\":"<<std::quoted(o.puzzle_story_function)
          <<",\"moves\":"<<move_<<",\"result\":"<<o.puzzle_story_result<<",\"position\":["<<o.puzzle_story_position[0]<<','<<o.puzzle_story_position[1]<<','<<o.puzzle_story_position[2]<<"]}";}
        if(stage_==Stage::ready){
            if(!o.puzzle_story_positioned||!o.scene||o.game_state!=1||!o.hud_ready||!o.puzzle_story_unlocked||o.dialogue)return false;
            Check(o.world=="M07"&&o.area=="6"&&o.story==41602&&o.puzzle_story_mechanism==0&&o.puzzle_story_wall,"source archive must have original unsolved NO006 mechanism");
            machines_=o.puzzle_story_machines;globals_=o.puzzle_story_globals;start_=frame;
            Space(o.window,frame);stage_=Stage::enter_cancel;return false;
        }
        if(frame-start_>2200u)throw std::runtime_error("original puzzle story did not finish; see puzzle-story-progress.json");
        Check(o.world=="M07"&&o.area=="6"&&o.story==41602,"puzzle story must preserve original scene/story");
        if(space_held_){
            if(frame<due_)return false;
            Check(PostMessageW(o.window,WM_KEYUP,VK_SPACE,0xc0000001u|(57u<<16)),"story mechanism ordinary Space up");space_held_=false;
            return false;
        }
        if(stage_==Stage::enter_cancel){
            if(!Active(o))return false;
            context_=o.puzzle_story_context;frozen_=o.puzzle_story_frozen;CheckActive(o);
            Check(o.puzzle_story_counter==80&&o.puzzle_story_tiles.size()==9,"func7004 must open source layout3");
            capture(output/"puzzle-story-cancel.rgba");
            const auto r=o.presentation->Puzzle()->Rectangle("BtnClose");Pointer(o.window,r[0]+r[2]/2,r[1]+r[3]/2);
            stage_=Stage::cancelled;return false;
        }
        if(stage_==Stage::cancelled){
            if(o.game_state!=1||!o.puzzle_story_event_finished||!o.puzzle_story_unlocked||!o.puzzle_story_hud)return false;
            Check(!o.puzzle_story_wait&&!o.presentation->Puzzle()->Snapshot().document_open&&o.puzzle_story_result==0&&o.puzzle_story_mechanism==0&&o.puzzle_story_wall&&o.puzzle_story_machines==machines_&&o.puzzle_story_globals==globals_,"original cancellation must preserve mechanism/globals and resume/unlock script");
            capture(output/"puzzle-story-cancel-return.rgba");Space(o.window,frame);stage_=Stage::reenter;return false;
        }
        if(stage_==Stage::reenter){
            if(!Active(o))return false;
            context_=o.puzzle_story_context;frozen_=o.puzzle_story_frozen;CheckActive(o);
            Check(o.puzzle_story_result==0&&o.puzzle_story_counter==80&&o.puzzle_story_tiles.size()==9,"original mechanism must reopen source layout3");
            stage_=Stage::select;
        }
        if(stage_==Stage::select){
            CheckActive(o);before_=o.puzzle_story_tiles;const auto& action=plan.at(move_);
            const auto tile=std::find_if(before_.begin(),before_.end(),[&](const auto& t){return t.property==action.property;});
            Check(tile!=before_.end(),"source puzzle plan property missing");
            const auto page=o.presentation->Puzzle();const auto r=page->Rectangle("StaticBoard");
            const auto x=r[0]+(tile->origin[0]+.5f)*o.puzzle_story_cell[0],y=r[1]+(tile->origin[1]+.5f)*o.puzzle_story_cell[1];
            Check(page->HitControl(x,y)=="StaticBoard","story puzzle point must hit actual source board");
            Pointer(o.window,x,y);stage_=Stage::move;return false;
        }
        if(stage_==Stage::move){
            CheckActive(o);Check(o.puzzle_story_selected,"ordinary pointer must select story puzzle tile");
            const auto key=plan.at(move_).key;const auto scan=key==VK_LEFT?203u:key==VK_RIGHT?205u:key==VK_UP?200u:208u;
            QueueSmokeKey(o.window,key,scan);stage_=Stage::verify;return false;
        }
        if(stage_==Stage::verify){
            CheckActive(o);const auto& action=plan.at(move_);auto expected=before_;
            for(auto& tile:expected)if(tile.property==action.property)tile.origin={action.x,action.y};
            Check(o.puzzle_story_tiles==expected,"original game rejected story puzzle move or moved another tile");checks_+=unsigned(expected.size());
            if(++move_<plan.size()){Check(o.puzzle_story_result==0,"story puzzle completed before final source move");stage_=Stage::select;return false;}
            Check(o.puzzle_story_result==1,"ordinary source moves must produce real success");success_frame_=frame;stage_=Stage::result;return false;
        }
        if(stage_==Stage::result){
            if(Active(o)){
                CheckActive(o);Check(o.puzzle_story_result==1,"success must persist while original close timer waits");
                if(!captured_&&frame-success_frame_>=30u){capture(output/"puzzle-story-success.rgba");captured_=true;}
                return false;
            }
            Check(captured_&&frame-success_frame_>=230u,"story success must wait original four-second close");
            Check(!o.presentation->Puzzle()->Snapshot().document_open,"story return must release puzzle document");
            stage_=Stage::returned;
        }
        if(stage_==Stage::returned){
            if(!o.puzzle_story_event_finished||!o.puzzle_story_unlocked||!o.puzzle_story_hud)return false;
            Check(!o.puzzle_story_wait&&o.puzzle_story_result==1&&o.puzzle_story_mechanism==1&&!o.puzzle_story_wall,"same original script must consume success and open wall");
            auto expected=globals_;expected[6]=1;
            Check(o.puzzle_story_globals==expected,"original success must change maze_var6 only among all48 live globals");
            Check(o.puzzle_story_machines!=machines_,"original GOMTouch must actually change machinery");
            capture(output/"puzzle-story-opened.rgba");stage_=Stage::settle;
        }
        if(stage_==Stage::settle){
            Check(o.scene&&o.game_state==1&&o.puzzle_story_unlocked&&o.puzzle_story_hud&&o.puzzle_story_mechanism==1&&!o.puzzle_story_wall&&!o.puzzle_story_wait&&!o.presentation->Puzzle()->Snapshot().document_open,"opened mechanism must settle with original Scene/HUD restored");
            if(++settled_<30u)return false;
            std::ofstream r(output/"gameplay.json");
            r<<"{\"status\":\"passed\",\"scope\":\"original NO006_key interaction, func7004 cancellation/reopen/success and original mechanism result\","
             "\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"puzzle_backend\":\"rmlui\","
             "\"ordinary_keyboard_input\":true,\"ordinary_pointer_input\":true,\"cancel_reopen_confirm\":true,\"actual_archive_restore\":true,"
             "\"player_scene_and_animation_bound\":true,\"loaded_slot\":0,\"loaded_scene_frames\":30,\"world\":\"M07\",\"area\":\"6\","
             "\"story\":41602,\"expected_header_story\":41602,\"original_gob_interaction\":true,\"actual_story_puzzle_entry\":true,"
             "\"SDK_entry_fixture\":false,\"bounded_actor_positioning\":true,\"natural_navigation\":false,\"cancel_preserves_mechanism\":true,"
             "\"same_suspended_context\":true,\"actual_success\":true,\"original_wall_opened\":true,\"original_machine_action\":true,"
             "\"player_hud_restored\":true,\"puzzle_document_released\":true,\"source_layout\":3,\"moves\":"<<move_
             <<",\"mechanism_variable\":\"maze_var6\",\"mechanism_original_address\":\"0x90ded8\",\"mechanism_before\":0,\"mechanism_after\":1,\"all48_globals_verified\":true"
             <<",\"tile_checks\":"<<checks_<<",\"post_result_frames\":"<<settled_<<",\"frames\":"<<frame<<",\"loading_frames\":"<<o.loading_frames
             <<",\"movie_escape_inputs\":0,\"all_ui_migrated\":false,\"full_game_teardown\":false}";
            r.close();Check(bool(r),"cannot save original puzzle story receipt");return true;
        }
        return false;
    }
};
NativePuzzleStorySmoke::NativePuzzleStorySmoke():impl_(std::make_unique<Impl>()){}
NativePuzzleStorySmoke::~NativePuzzleStorySmoke()=default;
bool NativePuzzleStorySmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
    const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,output,capture);}
}
