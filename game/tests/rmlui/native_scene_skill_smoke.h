#pragma once
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include "ui/game/text_window_view.h"
#include <filesystem>
#include <fstream>
#include <functional>

namespace pal4::rmlui::test {
class NativeSceneSkillSmoke final {
    unsigned stage_{},due_{},casts_{},action_{},last_cast_{};
    int original_{},before_{},cost_{};
    bool pointer_=true,done_{};
    static void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
    void Activate(const NativeSmokeObservation& o,unsigned frame){
        before_=o.scene_skill_resource;
        if(pointer_){
            const auto box=o.presentation->Minimap()->Rectangle("BtnSkill");RECT client{};
            Require(GetClientRect(o.window,&client)!=FALSE,"scene skill pointer client");
            const auto scale=std::min(client.right/800.f,client.bottom/600.f);
            const int x=int((client.right-800*scale)/2+(box[0]+box[2]/2)*scale),y=int((client.bottom-600*scale)/2+(box[1]+box[3]/2)*scale);
            for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})Require(PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,unsigned((y<<16)|x))!=FALSE,"scene skill ordinary mouse");
        }else QueueSmokeKey(o.window,'C',46u);
        pointer_=false;due_=frame+2;
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
        const std::function<void(const std::filesystem::path&)>& capture){
        if(done_)return true;
        if(frame<due_)return false;
        if(stage_==0){
            if(!o.hud_ready||!o.scene||o.game_state!=1)return false;
            std::ofstream source(output/"scene-skill-source.json");source<<"{\"visible\":"<<o.scene_skill_visible<<",\"enabled\":"<<o.scene_skill_enabled<<",\"action\":"<<o.scene_skill_action<<",\"resource\":"<<o.scene_skill_resource<<"}";source.close();
            Require(o.scene_skill_visible&&o.scene_skill_enabled,"source scene does not expose skill button; select an eligible source archive");
            Require(o.scene_skills.empty()&&o.scene_skill_action<4u,"source skill records/action fixture precondition");
            action_=o.scene_skill_action;original_=o.scene_skill_resource;cost_=action_==0u?15:action_==2u?20:5;
            Require(original_>=cost_*2,"source archive lacks resource for pointer and keyboard positive skill actions");
            Activate(o,frame);stage_=1;
        }else if(stage_==1){
            Require(o.game_state==1&&o.scene_skill_action==action_&&o.scene_skill_resource==before_-cost_,"ordinary skill did not debit the actual selected player");
            ++casts_;last_cast_=frame;
            Require(o.scene_skills.size()==casts_,"skill did not create one real active record");
            const auto& record=o.scene_skills.back();Require(record.action==action_&&record.duration==10.f&&record.elapsed>=0.f,"original skill record/action/ten-second timer");
            if(action_==0u)Require(record.actor&&o.scene_skill_snares==casts_,"actual OM05 actor creation absent");
            if(action_==2u)Require(record.effect_id&&record.effect_system,"actual enthrall effect handle absent");
            if(casts_==1u)capture(output/"scene-skill-active.rgba");
            if(o.scene_skill_resource>=cost_){Activate(o,frame);}else{Activate(o,frame);stage_=2;}
        }else if(stage_==2){
            Require(o.scene_skill_resource==before_&&o.scene_skills.size()==casts_&&o.presentation->HintVisible(),"insufficient skill resource changed state or omitted hint");
            std::string text;for(const auto& line:o.presentation->HintSnapshot().lines)text+=line;
            Require(text==o.scene_skill_warning,"insufficient skill text is not actual GameString0x6c");
            capture(output/"scene-skill-insufficient.rgba");due_=frame+180;stage_=3;
        }else if(stage_==3){
            Require(!o.presentation->HintVisible(),"source two-second insufficient hint did not retire");
            due_=last_cast_+730;stage_=4;
        }else if(stage_==4){
            Require(o.scene_skills.empty()&&!o.scene_skill_snares,"actual ten-second skill records/fade actors did not retire");
            Require(o.scene_skill_resource==original_-int(casts_)*cost_,"timed skills changed actual persistent resource after debit");
            capture(output/"scene-skill-retired.rgba");
            std::ofstream report(output/"scene-skill.json");report<<"{\"status\":\"passed\",\"ordinary_pointer_and_keyboard\":true,\"actual_debit\":true,\"actual_record\":true,\"insufficient_database_hint\":true,\"two_second_hint\":true,\"ten_second_retirement\":true,\"action\":"<<action_<<",\"casts\":"<<casts_<<",\"original_resource\":"<<original_<<",\"full_skill_family\":false}";
            Require(bool(report),"scene skill receipt");done_=true;return true;
        }
        return false;
    }
    void AfterArchive(const NativeSmokeObservation& o,const std::filesystem::path& output){
        Require(done_&&o.scene_skill_resource==original_&&o.scene_skills.empty()&&!o.scene_skill_snares,"actual archive did not restore source skill resource/retire records");
        std::ofstream report(output/"scene-skill-after-load.json");report<<"{\"status\":\"passed\",\"actual_resource_restore\":true,\"records_retired\":true}";
        Require(bool(report),"scene skill after-load receipt");
    }
};
}
