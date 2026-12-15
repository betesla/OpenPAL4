#pragma once
#include "native_smoke_observation.h"
#include <filesystem>
#include <fstream>
#include <cmath>
namespace pal4::rmlui::test {
class NativeRoleStateSmoke final {
    std::filesystem::path output_;unsigned stage_{},due_{},last_stage_=~0u,stage_frame_{},scene_frames_{};
    std::array<unsigned,4> original_{};
    static void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
public:
    explicit NativeRoleStateSmoke(std::filesystem::path output):output_(std::move(output)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto& ui=*o.presentation;const auto view=ui.RoleState();
        if(last_stage_!=stage_){last_stage_=stage_;stage_frame_=frame;std::ofstream report(output_/"role-progress.json");report<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"visible\":"<<(view&&view->Presented())<<"}";}
        Check(frame-stage_frame_<180,"actual Role flow stalled");if(frame<due_)return false;
        const auto key=[&](unsigned key,unsigned scan){QueueSmokeKey(o.window,key,scan);due_=frame+2;};
        const auto click=[&](unsigned i,bool cancel=false){const auto box=view->Rectangle("RolePanel"+std::to_string(i+1));RECT client{};Check(GetClientRect(o.window,&client)!=FALSE,"role client rectangle");const auto scale=std::min(client.right/800.f,client.bottom/600.f);
            const auto x=int((client.right-800*scale)/2+(box[0]+30)*scale),y=int((client.bottom-600*scale)/2+(box[1]+100)*scale);const auto point=unsigned((y<<16)|x);
            for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"role cancel");Check(PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"role ordinary click");}due_=frame+2;};
        const auto verify=[&]{Check(view&&view->Presented()&&o.role_observed&&o.role_legacy_absent&&!o.role_legacy_visible&&o.role_actual_stats,"Role original live data and absent legacy layout");Check(o.role_active>=2&&o.role_scene_policy==2,"Role swap fixture requires original permitted policy");
            for(const auto& [name,source]:o.role_original_rectangles){if(!view->IsVisible(name,true))continue;const auto modern=view->Rectangle(name);for(unsigned j=0;j<4;++j)if(std::abs(modern[j]-source[j])>=.02f)throw std::runtime_error("Role original geometry "+name+" axis="+std::to_string(j)+" modern="+std::to_string(modern[j])+" source="+std::to_string(source[j]));}
            for(unsigned i=0;i<o.role_active;++i){const auto name="RoleLevel"+std::to_string(i+1);Check(view->Snapshot().controls.at(name).level.has_value(),"Role semantic level missing");}};
        if(stage_==0&&o.scene&&o.game_state==1){key(VK_F1,59);stage_=1;}
        else if(stage_==1&&view&&view->Presented()){capture(output_/"role-open.rgba");verify();original_=o.role_players;click(0,true);stage_=2;}
        else if(stage_==2){verify();for(auto selection:o.role_selections)Check(selection!=2,"cancelled Role click selected a card");click(0);stage_=3;}
        else if(stage_==3){verify();Check(o.role_selections[0]==2,"first Role click did not select");capture(output_/"role-selected.rgba");click(1);stage_=4;}
        else if(stage_==4){verify();Check(o.role_players[0]==original_[1]&&o.role_players[1]==original_[0],"second Role click did not swap actual party order");capture(output_/"role-swapped.rgba");key(VK_ESCAPE,1);stage_=5;}
        else if(stage_==5&&view&&!view->Presented()&&o.game_state==2){Check(view&&!view->Presented()&&!view->Snapshot().document_open,"Role document retained after Escape");key(VK_F1,59);stage_=6;}
        else if(stage_==6&&view&&view->Presented()){verify();Check(o.role_players[0]==original_[1]&&o.role_players[1]==original_[0],"Role order lost on reopen");capture(output_/"role-reopened.rgba");key(VK_RETURN,28);stage_=7;}
        else if(stage_==7){verify();Check(o.role_selections[0]==2,"Role keyboard activation did not select");key(VK_RIGHT,205);stage_=8;}
        else if(stage_==8){verify();key(VK_RETURN,28);stage_=9;}
        else if(stage_==9){verify();Check(o.role_players==original_,"Role keyboard swap did not restore actual party");key(VK_ESCAPE,1);stage_=10;}
        else if(stage_==10&&o.game_state==2){key(VK_ESCAPE,1);stage_=11;}
        else if(stage_==11&&o.scene&&o.game_state==1){Check(!view->Presented()&&!view->Snapshot().document_open,"Role return document active");if(++scene_frames_<30)return false;capture(output_/"after-role.rgba");std::ofstream report(output_/"gameplay.json");report<<"{\"status\":\"passed\",\"scope\":\"actual native RoleStateWindow\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"role_backend\":\"rmlui\",\"role_actual_stats\":true,\"role_source_geometry\":true,\"role_live_levels\":true,\"role_legacy_hidden\":true,\"role_legacy_layout_absent\":true,\"role_cancel_selection\":true,\"role_mouse_party_swap\":true,\"role_keyboard_party_swap\":true,\"role_reopen_order\":true,\"post_role_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";report.close();Check(bool(report),"Role game receipt");return true;}
        return false;
    }
};
}
