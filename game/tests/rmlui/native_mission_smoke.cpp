#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_mission_smoke.h"
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <cmath>
#include <fstream>
namespace pal4::rmlui::test {
class NativeMissionSmoke::Impl final {
    std::filesystem::path out_;unsigned stage_{},last_{~0u},start_{},due_{},tasks_{},chapters_{},target_{},scene_frames_{};float scroll_{};std::vector<int> story_;
    static void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
public:
    explicit Impl(std::filesystem::path out):out_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Mission();
        if(last_!=stage_){last_=stage_;start_=frame;std::ofstream f(out_/"mission-progress.json");f<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"visible\":"<<o.mission_visible<<",\"mission_mode\":"<<o.mission_mode<<",\"activity\":"<<o.mission_activity_offset<<"}";}
        Check(frame-start_<600,"Mission game flow stalled");if(frame<due_)return false;
        const auto key=[&](unsigned vk,unsigned scan){QueueSmokeKey(o.window,vk,scan);due_=frame+2;};
        const auto click=[&](std::array<float,4> r,bool cancel=false){RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Mission client");const float s=std::min(c.right/800.f,c.bottom/600.f);const int x=int((c.right-800*s)/2+(r[0]+r[2]/2)*s),y=int((c.bottom-600*s)/2+(r[1]+r[3]/2)*s);const auto p=unsigned((y<<16)|x);for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Mission cancel input");Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,p)!=FALSE,"Mission pointer input");}due_=frame+2;};
        const auto verify=[&]{if(!o.mission_visible||!o.mission_legacy_hidden||!o.mission_legacy_absent||!o.mission_geometry||!o.mission_rows_valid||!o.mission_details_valid)throw std::runtime_error("Mission actual validation hidden="+std::to_string(o.mission_legacy_hidden)+" geometry="+std::to_string(o.mission_geometry)+" rows="+std::to_string(o.mission_rows_valid)+" detail="+std::to_string(o.mission_details_valid)+" "+o.mission_geometry_error);Check(o.mission_story_words==story_,"Mission browsing changed live Story state");};
        if(stage_==0&&o.scene&&o.game_state==1){key(VK_F6,64);stage_=1;}
        else if(stage_==1&&o.mission_visible){story_=o.mission_story_words;verify();const auto s=view->ListSnapshot("List");tasks_=unsigned(s.rows.size());Check(o.mission_mode&&tasks_>2,"M19 Mission task rows absent");capture(out_/"mission-tasks.rgba");key(VK_DOWN,208);stage_=2;}
        else if(stage_==2){verify();Check(view->ListSnapshot("List").hover==1,"Mission original keyboard hover");capture(out_/"mission-task-detail.rgba");click(view->Rectangle("BtnScenario"),true);stage_=3;}
        else if(stage_==3){verify();Check(o.mission_mode&&o.mission_navigation==1,"cancelled Mission tab must track release without activation");key(VK_ESCAPE,1);stage_=301;}
        else if(stage_==301){verify();Check(o.mission_activity_offset==0x28&&o.mission_navigation==1,"Mission cancel then return to source tab navigation");key(VK_RETURN,28);stage_=4;}
        else if(stage_==4&&!o.mission_mode){verify();const auto s=view->ListSnapshot("List"),r=view->ListSnapshot("ListStory");chapters_=unsigned(s.rows.size());Check(chapters_>3&&r.rows.size()==chapters_&&s.hover==int(chapters_-1),"Mission original chapter initial last row");capture(out_/"mission-chapters.rgba");key(VK_UP,200);key(VK_UP,200);stage_=5;}
        else if(stage_==5){verify();const auto s=view->ListSnapshot("List"),r=view->ListSnapshot("ListStory");Check(s.hover==int(chapters_-3)&&std::abs(r.scroll-r.tops[s.hover])<.02f,"Mission chapter hover did not align actual summary");target_=unsigned(s.hover);scroll_=r.scroll;key(VK_RETURN,28);stage_=6;}
        else if(stage_==6){verify();Check(o.mission_activity_offset==0x48&&view->IsVisible("ImgDisusedMask"),"Mission Enter did not activate original chapter scroll/mask");key(VK_DOWN,208);stage_=7;}
        else if(stage_==7){verify();const auto r=view->ListSnapshot("ListStory");Check(std::abs(r.scroll-scroll_-15)<.02f,"Mission chapter original15-pixel keyboard scroll");capture(out_/"mission-chapter-scroll.rgba");stage_=8;}
        else if(stage_==8){verify();const auto r=view->ListSnapshot("ListStory");if(r.scroll<r.tops[target_+1]+5){for(unsigned i=0;i<4;++i)key(VK_DOWN,208);return false;}scroll_=r.scroll;const auto box=view->Rectangle("ListStory");click({box[0]+r.area[2]+10,box[1]+r.area[0]+8,10,10});stage_=9;}
        else if(stage_==9){verify();const auto left=view->ListSnapshot("List"),right=view->ListSnapshot("ListStory");Check(right.selected>=0&&right.selected!=int(target_)&&left.hover>=0&&left.rows[left.hover].key==right.rows[right.selected].key&&std::abs(right.scroll-scroll_)<.02f,"Mission Story click did not synchronize left selection and preserve scroll");capture(out_/"mission-chapter-click.rgba");key(VK_ESCAPE,1);stage_=10;}
        else if(stage_==10){verify();Check(!view->IsVisible("ImgDisusedMask")&&o.mission_activity_offset==0x40,"Mission layered chapter Escape");key('1',2);stage_=11;}
        else if(stage_==11&&o.mission_mode){verify();Check(view->ListSnapshot("List").rows.size()==tasks_,"Mission shortcut task list changed records");key('2',3);stage_=12;}
        else if(stage_==12&&!o.mission_mode){verify();Check(view->ListSnapshot("List").rows.size()==chapters_,"Mission repeated chapter population changed records");click(view->Rectangle("BtnMission"));stage_=121;}
        else if(stage_==121){verify();Check(o.mission_mode&&o.mission_navigation==0,"ordinary Mission tab release tracking");click(view->Rectangle("BtnScenario"));stage_=122;}
        else if(stage_==122){verify();Check(!o.mission_mode&&o.mission_navigation==1,"ordinary chapter tab release tracking");stage_=13;}
        else if(stage_==13){if(o.mission_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){Check(o.mission_story_words==story_,"Mission return changed Story");Check(!view||!view->Snapshot().document_open,"Mission document retained after close");key(VK_F6,64);stage_=14;}}
        else if(stage_==14&&o.mission_visible){verify();Check(o.mission_mode,"Mission reopen must reset original task tab");capture(out_/"mission-reopened.rgba");stage_=15;}
        else if(stage_==15){if(o.mission_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){Check(o.mission_story_words==story_,"Mission final Scene changed Story");if(++scene_frames_<30)return false;Check(!view||!view->Snapshot().document_open,"Mission final document retained");capture(out_/"mission-scene.rgba");std::ofstream f(out_/"gameplay.json");f<<"{\"status\":\"passed\",\"scope\":\"actual Mission tasks, chapters and synchronization\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"mission_backend\":\"rmlui\",\"source_geometry\":true,\"actual_task_and_chapter_rows\":true,\"actual_task_details\":true,\"legacy_hidden\":true,\"legacy_layout_absent\":true,\"cancel_release_keyboard\":true,\"ordinary_tab_release_tracking\":true,\"chapter_keyboard_scroll\":true,\"chapter_mouse_sync\":true,\"tab_cancel_and_shortcuts\":true,\"story_preserved\":true,\"layered_escape_and_reopen\":true,\"document_release\":true,\"task_rows\":"<<tasks_<<",\"chapter_rows\":"<<chapters_<<",\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(f),"Mission receipt");return true;}}
        return false;
    }
};
NativeMissionSmoke::NativeMissionSmoke(std::filesystem::path out):impl_(std::make_unique<Impl>(std::move(out))){}
NativeMissionSmoke::~NativeMissionSmoke()=default;
bool NativeMissionSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,capture);}
}
