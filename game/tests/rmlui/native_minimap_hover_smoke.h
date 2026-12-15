#pragma once
#include "native_smoke_observation.h"
#include "ui/game/text_window_view.h"
#include "ui/rmlui/views/viewport.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>

namespace pal4::rmlui::test {
class NativeMinimapHoverSmoke final {
    unsigned stage_{},due_{},clock_before_{},shown_frame_{};
    ObservedMinimapHover target_{};bool saw_modal_close_{};
    static void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
    static void Move(const NativeSmokeObservation& o,std::array<float,2> point){
        RECT r{};Require(GetClientRect(o.window,&r)!=FALSE,"minimap hover client");
        const auto pixels=UiViewport(r.right,r.bottom).ToPixels(point[0],point[1]);
        Require(PostMessageW(o.window,WM_MOUSEMOVE,0,
            MAKELPARAM(std::lround(pixels[0]),std::lround(pixels[1])))!=FALSE,"minimap ordinary hover input");
    }
    void CheckText(const NativeSmokeObservation& o){
        const auto s=o.presentation->MinimapHintSnapshot();std::string text;
        for(const auto& line:s.lines){if(!text.empty())text+='\n';text+=line;}
        Require(s.visible&&s.hint&&s.layout=="minimaphintWindow"&&text==target_.text,
            "minimap actual MapInfo/GameString text or source hint layout mismatch");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
        const std::function<void(const std::filesystem::path&)>& capture){
        if(stage_==7){if(!o.presentation->SceneHud()->Presented()){
            Require(!o.presentation->MinimapHintVisible(),"modal HUD hide retained minimap hint");saw_modal_close_=true;
        }return true;}
        if(frame<due_)return false;
        if(stage_==0){if(!o.hud_ready||!o.scene||o.game_state!=1)return false;
            Require(!o.minimap_hover_targets.empty()&&o.minimap_blank.has_value(),"source scene has no MapInfo hover/blank oracle; use a populated source slot");
            target_=o.minimap_hover_targets.front();clock_before_=o.minimap_hint_clocks;
            Move(o,target_.point);due_=frame+2;stage_=1;
        }else if(stage_==1){CheckText(o);capture(output/"minimap-hover.rgba");Move(o,*o.minimap_blank);due_=frame+2;stage_=2;
        }else if(stage_==2){Require(!o.presentation->MinimapHintVisible(),"empty original minimap hit did not close hint");
            Require(o.minimap_hint_clocks==clock_before_,"blank close was substituted with timer expiry");Move(o,target_.point);due_=frame+2;stage_=3;
        }else if(stage_==3){CheckText(o);shown_frame_=frame;Move(o,{400,300});due_=frame+20;stage_=4;
        }else if(stage_==4){CheckText(o);Require(o.minimap_hint_clocks==clock_before_,"minimap clock expired before original duration");due_=shown_frame_+270;stage_=5;
        }else if(stage_==5){Require(!o.presentation->MinimapHintVisible()&&o.minimap_hint_clocks==clock_before_+1,"original four-second minimap timer did not close hint exactly once");
            Move(o,target_.point);due_=frame+2;stage_=6;
        }else if(stage_==6){CheckText(o);capture(output/"minimap-hover-reopened.rgba");
            std::ofstream report(output/"minimap-hover.json");report<<"{\"status\":\"passed\",\"ordinary_window_input\":true,\"actual_icon_lookup\":true,\"actual_gob_map_info\":true,\"actual_game_string\":true,\"source_layout\":true,\"blank_closes\":true,\"four_second_game_timer\":true,\"reopen\":true,\"map_info\":"<<target_.map_info<<",\"game_string\":"<<target_.game_string<<",\"bounded_actor_positioning\":"<<(o.minimap_hover_positioned?"true":"false")<<",\"natural_hover_access\":"<<(o.minimap_hover_positioned?"false":"true")<<",\"full_visual_parity\":false}";
            Require(bool(report),"minimap hover receipt");stage_=7;return true;
        }
        return false;
    }
    void AfterArchive(const NativeSmokeObservation& o,const std::filesystem::path& output){
        Require(stage_==7&&saw_modal_close_&&!o.presentation->MinimapHintVisible(),"minimap hover modal/actual-load retirement");
        std::ofstream report(output/"minimap-hover-after-load.json");report<<"{\"status\":\"passed\",\"modal_closed\":true,\"actual_load_retired\":true}";
        Require(bool(report),"minimap hover after-load receipt");
    }
};
} // namespace pal4::rmlui::test
