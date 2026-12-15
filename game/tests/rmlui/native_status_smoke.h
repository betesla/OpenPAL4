#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include <fstream>
#include <cmath>
namespace pal4::rmlui::test {
class NativeStatusSmoke final {
    unsigned stage{},started{},due{},presses{},opened{},settled{};int hp{};
    std::array<float,3> position{};
    bool middle_captured{};
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    static void Enter(HWND w,bool down){Check(PostMessageW(w,down?WM_KEYDOWN:WM_KEYUP,VK_RETURN,(down?1u:0xc0000001u)|(28u<<16)),"status ordinary Enter phase");}
    static void Mouse(HWND w,bool cancel){const auto p=SmokeSourcePoint(w,400,500);Check(PostMessageW(w,WM_MOUSEMOVE,0,p)&&PostMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,p),"status ordinary mouse press");if(cancel)Check(PostMessageW(w,WM_CANCELMODE,0,0),"status pointer cancel");Check(PostMessageW(w,WM_LBUTTONUP,0,p),"status ordinary mouse release");}
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,const std::function<void(const std::filesystem::path&)>& capture){
        if(!started)started=frame;Check(frame-started<7000,"status windows did not complete original gameplay continuations");
        {std::ofstream t(output/"status-trace.jsonl",std::ios::app);t<<"{\"frame\":"<<frame<<",\"stage\":"<<stage<<",\"mode\":"<<o.status_mode<<",\"click\":"<<o.status_visible[0]<<",\"repeat\":"<<o.status_visible[1]<<",\"progress\":"<<o.status_progress[0]<<",\"pointer\":"<<o.status_pointer_x<<",\"hp\":"<<o.status_hp<<",\"periodic\":"<<o.status_periodic<<",\"movement\":"<<o.status_movement<<"}\n";}
        switch(stage){
        case 0:Check(o.scene&&o.player_scene_ready&&!o.loading&&bool(o.status_invoke),"status starts in actual loaded scene");position=o.status_player_position;o.status_invoke(1);++opened;due=frame+2;stage=1;break;
        case 1:if(frame<due)break;Check(o.status_visible[0]&&o.status_mode==1&&o.status_periodic&&!o.hud_visible,"actual giEnableSTS1 opens click page and original periodic status");Check(o.status_progress[0]==0,"click begins empty");capture(output/"status-click-open.rgba");Enter(o.window,true);stage=2;break;
        case 2:Check(o.status_visible[0]&&o.status_progress[0]==0,"ClickGame advances on key up, not key down");o.status_invoke(1);++opened;Enter(o.window,false);stage=17;break;
        case 17:Check(o.status_visible[0]&&o.status_progress[0]==0,"old key release cannot advance reopened ClickGame");QueueSmokeKey(o.window,VK_RETURN,28);stage=3;break;
        case 3:Check(o.status_progress[0]>.027f&&o.status_progress[0]<.029f,"ClickGame key release advances original step");Enter(o.window,true);Check(PostMessageW(o.window,WM_CANCELMODE,0,0),"status key cancellation");Enter(o.window,false);Mouse(o.window,true);stage=4;break;
        case 4:Check(o.status_progress[0]>.027f&&o.status_progress[0]<.029f,"cancelled pointer does not advance click page");Mouse(o.window,false);stage=5;break;
        case 5:Check(o.status_progress[0]>.055f&&o.status_progress[0]<.057f,"real mouse click advances original step");presses=2;stage=6;due=frame;break;
        case 6:
            Check(o.status_player_position==position,"status input does not move the original player");
            if(presses==18&&!middle_captured){capture(output/"status-click-half.rgba");middle_captured=true;}
            if(o.status_visible[0]||o.status_mode){if(o.status_visible[0]&&frame>=due&&presses<36){QueueSmokeKey(o.window,VK_RETURN,28);++presses;due=frame+2;}break;}
            Check(presses==36&&!o.status_mode&&!o.status_periodic&&o.hud_visible,"click completion clears original status and restores HUD");
            capture(output/"status-click-completed.rgba");o.status_invoke(2);++opened;stage=7;break;
        case 7:
            Check(o.status_visible[1]&&o.status_mode==2,"actual giEnableSTS2 opens repeat page");
            if(o.status_pointer_x>=135.f&&o.status_pointer_x<=145.f){hp=o.status_hp;capture(output/"status-repeat-success.rgba");QueueSmokeKey(o.window,VK_RETURN,28);stage=8;}break;
        case 8:if(o.status_mode)break;Check(!o.status_visible[1]&&o.status_hp==hp&&!o.status_movement,"mode2 success preserves HP and clears mode");o.status_invoke(2);++opened;stage=9;break;
        case 9:Check(o.status_visible[1]&&o.status_pointer_x<100.f,"repeat reopened at original starting position");hp=o.status_hp;Enter(o.window,true);stage=10;break;
        case 10:if(o.status_mode)break;Check(!o.status_visible[1]&&o.status_hp<hp,"mode2 failure applies actual original player damage");Enter(o.window,false);capture(output/"status-repeat-damage.rgba");o.status_invoke(3);++opened;stage=11;break;
        case 11:Check(o.status_visible[1]&&o.status_mode==3,"actual giEnableSTS3 opens repeat page");if(o.status_pointer_x>=135.f&&o.status_pointer_x<=145.f){hp=o.status_hp;Mouse(o.window,false);stage=12;}break;
        case 12:if(o.status_mode)break;Check(!o.status_visible[1]&&!o.status_movement&&o.status_hp==hp,"mode3 successful mouse response avoids movement status");o.status_invoke(3);++opened;stage=13;break;
        case 13:if(o.status_visible[1]||o.status_mode)break;Check(o.status_movement,"repeat timeout enters actual movement status");capture(output/"status-movement-start.rgba");due=frame+1300;stage=14;break;
        case 14:if(o.status_movement){Check(frame<due,"original 20-second movement status expires");break;}Check(o.hud_visible,"movement status expiry retains scene HUD");o.status_invoke(1);++opened;stage=15;due=frame+1900;break;
        case 15:if(o.status_visible[0]||o.status_mode){Check(frame<due,"original 30-second ClickGame timeout");break;}Check(!o.status_periodic&&o.hud_visible,"ClickGame timeout clears periodic status and restores HUD");capture(output/"status-click-timeout.rgba");stage=16;break;
        case 16:if(++settled<30)break;Check(o.scene&&o.player_scene_ready&&!o.loading&&!o.status_mode&&!o.status_visible[0]&&!o.status_visible[1],"status settled scene after all original continuations");{
            std::ofstream result(output/"gameplay.json");result<<"{\"status\":\"passed\",\"scope\":\"actual SDK player status windows with original gameplay services\",\"sdk_opens\":"<<opened<<",\"click_inputs\":36,\"keyboard_release_verified\":true,\"keyboard_reopen_verified\":true,\"keyboard_cancel_verified\":true,\"pointer_cancel_verified\":true,\"repeat_success_modes\":2,\"repeat_damage_verified\":true,\"repeat_movement_timeout_verified\":true,\"click_timeout_verified\":true,\"bounded_sdk_fixture\":true,\"natural_story_entry\":false,\"all_ui_migrated\":false}";Check(bool(result),"status gameplay receipt");return true;} }
        return false;
    }
};
}
