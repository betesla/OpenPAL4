#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "ui/game/control_page_view.h"
#include <fstream>
#include <cmath>

namespace pal4::rmlui::test {
// Actual title input only. Database text and the activity count are read from
// their real owners; no direct presenter/service calls drive this workflow.
class NativeCastMenuSmoke final {
    unsigned stage_{},due_{},baseline_{},post_{};
    float scroll_{};
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    static void Near(float value,float expected,const char* why){Check(std::fabs(value-expected)<.02f,why);}
    static void Move(HWND window,float x,float y){Check(PostMessageW(window,WM_MOUSEMOVE,0,SmokeSourcePoint(window,x,y)),"Cast ordinary pointer move");}
    static void Click(HWND window,const std::array<float,4>& r,bool cancel=false){
        const auto point=SmokeSourcePoint(window,r[0]+r[2]/2,r[1]+r[3]/2);
        Check(PostMessageW(window,WM_MOUSEMOVE,0,point)&&PostMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,point),"Cast ordinary pointer down");
        if(cancel)Check(PostMessageW(window,WM_CANCELMODE,0,0),"Cast pointer cancellation");
        Check(PostMessageW(window,WM_LBUTTONUP,0,point),"Cast ordinary pointer up");
    }
    static void Record(const NativeSmokeObservation& o,const std::shared_ptr<portable::ControlPageView>& view,unsigned id){
        Check(view&&view->Presented()&&view->IsVisible("PanelInfo"),"Cast source panel visible");
        Check(!view->IsEnabled(id==17?"BtnCast":"BtnWebsite")&&view->IsEnabled(id==17?"BtnWebsite":"BtnCast"),"Cast source selected button availability");
        Check(view->Snapshot().controls.at("EditInfo").text==std::optional{o.cast_source_texts.at(id)},"Cast publishes the complete original database text");
        const auto text=view->FormattedTextSnapshot("EditInfo");
        Check(text.visible&&!text.lines.empty()&&text.content_height>text.viewport_height&&text.maximum>10,"Cast source formatted text must wrap and scroll");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Cast();const bool shown=view&&view->Presented();
        {std::ofstream p(output/"cast-progress.json");p<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"shown\":"<<shown<<",\"activity\":"<<o.cast_activity_count;
            if(shown){const auto text=view->FormattedTextSnapshot("EditInfo");p<<",\"scroll\":"<<text.scroll<<",\"maximum\":"<<text.maximum;}p<<'}';}
        if(shown)Check(o.game_state==0&&!o.bink&&!o.scene,"Cast remains in actual Logo state");
        if(frame<due_)return false;due_=frame+2;
        if(stage_==0&&o.menu&&!o.loading){
            Check(o.cast_source_texts.size()==2,"Cast requires both actual source records");baseline_=o.cast_activity_count;
            for(unsigned i=0;i<4;++i)QueueSmokeKey(o.window,VK_DOWN,208);
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=1;return false;
        }
        if(stage_==1&&shown){
            Record(o,view,17);Check(!o.menu&&o.cast_activity_count==baseline_+2,"Cast opens navigation plus panel activities");
            Near(view->FormattedTextSnapshot("EditInfo").scroll,0,"Cast starts at source text top");
            capture(output/"cast-credits.rgba");QueueSmokeKey(o.window,VK_DOWN,208);stage_=2;return false;
        }
        if(stage_==2){
            Record(o,view,17);Near(view->FormattedTextSnapshot("EditInfo").scroll,10,"Cast source Down scrolls ten design pixels");
            QueueSmokeKey(o.window,VK_UP,200);QueueSmokeKey(o.window,VK_UP,200);stage_=3;return false;
        }
        if(stage_==3){
            Near(view->FormattedTextSnapshot("EditInfo").scroll,0,"Cast Up clamps at the view boundary");
            const auto r=view->Rectangle("EditInfo");Move(o.window,r[0]+r[2]/2,r[1]+r[3]/2);
            Check(PostMessageW(o.window,WM_MOUSEWHEEL,MAKEWPARAM(0,short(-120)),0),"Cast ordinary wheel");stage_=4;return false;
        }
        if(stage_==4){
            scroll_=view->FormattedTextSnapshot("EditInfo").scroll;Check(scroll_>0,"Cast wheel reaches actual formatted text");
            const auto r=view->Rectangle("EditInfo");const auto x=r[0]+r[2]/2,y=r[1]+r[3]/2;
            Check(PostMessageW(o.window,WM_LBUTTONDOWN,MK_LBUTTON,SmokeSourcePoint(o.window,x,y))&&PostMessageW(o.window,WM_MOUSEMOVE,MK_LBUTTON,SmokeSourcePoint(o.window,x,y-40))&&PostMessageW(o.window,WM_CANCELMODE,0,0)&&PostMessageW(o.window,WM_LBUTTONUP,0,SmokeSourcePoint(o.window,x,y-40)),"Cast content drag and cancellation");stage_=5;return false;
        }
        if(stage_==5){
            const auto text=view->FormattedTextSnapshot("EditInfo");Near(text.scroll,std::min(scroll_+40,text.maximum),"Cast drag moves the source text viewport");scroll_=text.scroll;
            const auto r=view->Rectangle("EditInfo");Move(o.window,r[0]+r[2]/2,r[1]+r[3]/2-70);stage_=6;return false;
        }
        if(stage_==6){
            Near(view->FormattedTextSnapshot("EditInfo").scroll,scroll_,"cancelled Cast drag cannot keep scrolling");
            capture(output/"cast-scrolled.rgba");Click(o.window,view->Rectangle("BtnWebsite"),true);stage_=7;return false;
        }
        if(stage_==7){Record(o,view,17);Click(o.window,view->Rectangle("BtnWebsite"));stage_=8;return false;}
        if(stage_==8){
            Record(o,view,18);capture(output/"cast-websites.rgba");QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=9;return false;
        }
        if(stage_==9){
            Check(shown&&!view->IsVisible("PanelInfo")&&view->IsEnabled("BtnCast")&&view->IsEnabled("BtnWebsite")&&o.cast_activity_count==baseline_+1,"Cast first Escape closes only panel and restores navigation");
            capture(output/"cast-panel-closed.rgba");QueueSmokeKey(o.window,VK_RIGHT,205);QueueSmokeKey(o.window,VK_RETURN,28);stage_=10;return false;
        }
        if(stage_==10){Record(o,view,17);QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=11;return false;}
        if(stage_==11){
            Check(shown&&!view->IsVisible("PanelInfo"),"Cast keyboard selection retains layered escape");
            QueueSmokeKey(o.window,VK_LEFT,203);QueueSmokeKey(o.window,VK_RETURN,28);stage_=12;return false;
        }
        if(stage_==12){Record(o,view,18);Click(o.window,view->Rectangle("BtnClose"));stage_=13;return false;}
        if(stage_==13&&o.menu){
            Check(!shown&&!view->Snapshot().document_open&&o.cast_activity_count==baseline_,"Cast close releases document and all descendant activities");
            Check(!view->FormattedTextSnapshot("EditInfo").visible&&!view->Snapshot().document_open,"closed Cast text observation must not reopen document");
            capture(output/"cast-menu-return.rgba");QueueSmokeKey(o.window,VK_RETURN,28);stage_=14;return false;
        }
        if(stage_==14&&shown){
            Record(o,view,17);Near(view->FormattedTextSnapshot("EditInfo").scroll,0,"Cast reopen rebuilds source text at top");
            QueueSmokeKey(o.window,VK_ESCAPE,1);QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=15;return false;
        }
        if(stage_==15&&o.menu){
            Check(!shown&&!view->Snapshot().document_open&&o.cast_activity_count==baseline_&&!view->FormattedTextSnapshot("EditInfo").visible,"Cast two Escapes return to menu without resources/input");
            if(++post_<10)return false;
            std::ofstream r(output/"gameplay.json");
            r<<"{\"status\":\"passed\",\"scope\":\"actual title Cast credits and related websites\",\"menu_backend\":\"rmlui\",\"cast_backend\":\"rmlui\",\"source_records\":2,\"ordinary_keyboard_input\":true,\"ordinary_pointer_input\":true,\"original_texts\":true,\"source_scroll_step\":true,\"scroll_bounds\":true,\"wheel_and_drag\":true,\"drag_cancel\":true,\"pointer_cancel\":true,\"keyboard_navigation\":true,\"layered_escape\":true,\"menu_return_and_reopen\":true,\"activities_restored\":true,\"documents_released\":true,\"closed_snapshot_no_reopen\":true,\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";
            r.close();Check(bool(r),"Cast receipt");return true;
        }
        return false;
    }
};
}
