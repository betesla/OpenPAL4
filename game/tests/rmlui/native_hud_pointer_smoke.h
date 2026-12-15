#pragma once
#include "native_smoke_observation.h"
#include "core/scene/native_scene_hud_input.h"
#include "ui/game/control_page_view.h"
#include <filesystem>
#include <fstream>
#include <functional>

namespace pal4::rmlui::test {
// Ordinary window messages into the selected production HUD and actual owners.
class NativeHudPointerSmoke final {
    unsigned stage_{},due_{},initial_mode_{},runs_{},trace_begin_{};
    std::string world_,area_;unsigned story_{};int money_{};
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
        const std::function<void(const std::filesystem::path&)>& capture){
        if(stage_==5)return true;
        if(frame<due_)return false;
        const auto hud=o.presentation->SceneHud();
        {std::ofstream progress(output/"hud-progress.json");progress<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"mode\":"<<o.hud_mode<<",\"pressed\":"<<o.hud_pressed<<",\"presented\":"<<(hud&&hud->Presented())<<",\"ready\":"<<o.hud_ready<<"}";}
        if(stage_==0){if(!o.hud_ready||!o.scene||o.game_state!=1||!hud||!hud->Presented())return false;
            if(!o.hud_legacy_hidden||o.hud_pressed)throw std::runtime_error("HUD source root still owns presentation/input");
            world_=o.world;area_=o.area;story_=o.story;money_=o.inventory_money;initial_mode_=o.hud_mode;trace_begin_=o.hud_pointer_trace.size();capture(output/"hud-scene.rgba");}
        else if(o.world!=world_||o.area!=area_||o.story!=story_||o.inventory_money!=money_||!o.hud_legacy_hidden||!hud||!hud->Presented())throw std::runtime_error("HUD pointer mutated unrelated game state");
        const auto pointer=[&](unsigned message){const auto r=hud->Rectangle("BtnRun");float x{},y{};bool hit{};
            for(float py=r[1]+1;py<r[1]+r[3]&&!hit;py+=2)for(float px=r[0]+1;px<r[0]+r[2];px+=2)if(hud->HitControl(px,py)=="BtnRun"){x=px;y=py;hit=true;break;}
            if(!hit)throw std::runtime_error("HUD production run button has no hit");RECT client{};if(!GetClientRect(o.window,&client))throw std::runtime_error("HUD client");
            const auto scale=std::min(client.right/800.f,client.bottom/600.f);const auto px=int((client.right-800*scale)/2+x*scale),py=int((client.bottom-600*scale)/2+y*scale);
            if(!PostMessageW(o.window,WM_MOUSEMOVE,0,unsigned((py<<16)|px))||!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,unsigned((py<<16)|px)))throw std::runtime_error("HUD ordinary pointer message");due_=frame+2;};
        if(stage_==0){pointer(WM_LBUTTONDOWN);stage_=1;}
        else if(stage_==1){if(!o.hud_pressed||o.hud_mode!=initial_mode_)throw std::runtime_error("HUD down did not preserve original press semantics");
            if(!PostMessageW(o.window,WM_CANCELMODE,0,0)||!PostMessageW(o.window,WM_LBUTTONUP,0,0))throw std::runtime_error("HUD ordinary cancel message");due_=frame+2;stage_=2;}
        else if(stage_==2){if(o.hud_pressed||o.hud_mode!=initial_mode_)throw std::runtime_error("HUD cancel changed movement mode");pointer(WM_LBUTTONDOWN);stage_=3;}
        else if(stage_==3){if(!o.hud_pressed)throw std::runtime_error("HUD run press flag missing");pointer(WM_LBUTTONUP);stage_=4;}
        else if(stage_==4){++runs_;if(o.hud_pressed||o.hud_mode!=(initial_mode_+runs_)%3)throw std::runtime_error("HUD actual conditional movement mode mismatch");
            if(runs_<3){pointer(WM_LBUTTONDOWN);stage_=3;return false;}
            using A=NativeSceneHudPointerAction;std::vector<unsigned> expected{unsigned(A::press),unsigned(A::cancel)};
            for(unsigned i=0;i<3;++i)for(auto action:{A::press,A::run,A::release})expected.push_back(unsigned(action));
            if(std::vector<unsigned>(o.hud_pointer_trace.begin()+trace_begin_,o.hud_pointer_trace.end())!=expected)throw std::runtime_error("HUD original synchronous action sequence mismatch");
            capture(output/"hud-after-run.rgba");std::ofstream report(output/"hud-pointer.json");
            report<<"{\"status\":\"passed\",\"backend\":\"rmlui\",\"ordinary_window_input\":true,\"actual_run_cycles\":3,\"mode_restored\":true,\"pointer_cancel\":true,\"original_press_release_flags\":true,\"legacy_portrait_hidden_detached\":true,\"unrelated_game_state_preserved\":true,\"minimap_migrated\":false,\"help_action_validated\":false}";
            if(!report)throw std::runtime_error("HUD pointer receipt");stage_=5;return true;
        }
        return false;
    }
};
}
