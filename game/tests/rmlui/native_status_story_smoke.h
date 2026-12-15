#pragma once
#include "native_smoke_observation.h"
#include <fstream>
#include <iomanip>
#include <cmath>
namespace pal4::rmlui::test {
class NativeStatusStorySmoke final {
    unsigned stage{},start{},due{},presses{},settled{};std::uint64_t before{};int hp{};
    unsigned target_area{3},held{},sample{},steps{},crossings{};std::string route_area;
    std::array<float,3> goal{},origin{};std::array<std::array<float,2>,4> deltas{};
    static constexpr std::array<unsigned,4> keys{'W','A','S','D'},scans{17,30,31,32};
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    void Stop(HWND window){if(held){const auto i=held-1;Check(PostMessageW(window,WM_KEYUP,keys[i],0xc0000001u|(scans[i]<<16)),"status route key release");held=0;}}
    void Move(const NativeSmokeObservation& o,unsigned frame){
        if(held){if(frame<due)return;const auto i=held-1;Stop(o.window);
            if(sample<4){deltas[i]={o.status_player_position[0]-origin[0],o.status_player_position[2]-origin[2]};++sample;}due=frame+2;return;}
        if(frame<due)return;unsigned direction=sample;
        if(sample>=4){float best=-1e30f;direction=0;
            for(unsigned i=0;i<4;++i){const auto d=deltas[i];const auto length=std::hypot(d[0],d[1]);if(length<.01f)continue;
                const auto score=(d[0]*(goal[0]-o.status_player_position[0])+d[1]*(goal[2]-o.status_player_position[2]))/length;
                if(score>best){best=score;direction=i;}}
            Check(best>-1e29f,"status source route has no ordinary movement");}
        Check(++steps<160,"status route did not cross actual source EVF");origin=o.status_player_position;
        Check(PostMessageW(o.window,WM_KEYDOWN,keys[direction],1u|(scans[direction]<<16)),"status route ordinary movement");
        held=direction+1;due=frame+(sample<4?8u:12u);
    }
public:
    NativeStatusStorySmoke(){
        std::array<wchar_t,8> area{};const auto n=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_STATUS_AREA",area.data(),unsigned(area.size()));
        if(n){Check(n==1&&area[0]>=L'1'&&area[0]<=L'3',"status route target area");target_area=unsigned(area[0]-L'0');}
    }
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(!start)start=frame;Check(frame-start<3000,"original status monster entry did not complete");
        {std::ofstream log(output/"status-story-trace.jsonl",std::ios::app);log<<"{\"frame\":"<<frame<<",\"stage\":"<<stage
            <<",\"mode\":"<<o.status_mode<<",\"queued\":"<<o.status_story_queued<<",\"function\":"<<std::quoted(o.status_story_last_function)
            <<",\"area\":"<<std::quoted(o.area)<<",\"loading\":"<<o.loading<<",\"unlocked\":"<<o.status_story_unlocked
            <<",\"position\":["<<o.status_player_position[0]<<','<<o.status_player_position[1]<<','<<o.status_player_position[2]<<']'
            <<",\"progress\":"<<o.status_progress[0]<<",\"hp\":"<<o.status_hp<<"}\n";}
        if(stage==0){
            if(o.loading||!o.scene||!o.player_scene_ready||!o.status_story_unlocked){Stop(o.window);return false;}
            Check(o.world=="M09","status route stays in actual source world");
            if(o.area!=std::to_string(target_area)){
                Check((o.area=="3"&&target_area<3)||(o.area=="2"&&target_area==1),"status route follows original adjacent areas");
                if(route_area!=o.area){Stop(o.window);sample=steps=0;deltas={};
                    Check(bool(o.prepare_status_story_crossing),"source crossing placement fixture available");
                    goal=o.prepare_status_story_crossing();route_area=o.area;++crossings;due=frame+2;return false;}
                Move(o,frame);return false;
            }
            Stop(o.window);
        }
        switch(stage){
        case 0:
            Check(o.scene&&o.player_scene_ready&&!o.loading&&bool(o.prepare_status_story)&&!o.status_invoke,"source story starts without synthetic status SDK callback");
            before=o.status_story_queued;o.prepare_status_story();stage=1;break;
        case 1:
            if(!o.status_mode)break;
            Check(o.status_story_queued>before&&o.status_story_last_function==o.status_story_function&&
                  o.status_mode==o.status_story_expected_mode&&!o.hud_visible,"actual source monster script opens matching status mode");
            hp=o.status_hp;capture(output/"status-story-open.rgba");stage=2;break;
        case 2:
            if(o.status_mode){
                if(o.status_story_expected_mode==1){
                    if(o.status_visible[0]&&presses<36&&frame>=due){QueueSmokeKey(o.window,VK_RETURN,28);++presses;due=frame+2;}
                }else if(!presses&&o.status_pointer_x>=135.f&&o.status_pointer_x<=145.f){QueueSmokeKey(o.window,VK_RETURN,28);++presses;}
                break;
            }
            Check(presses==(o.status_story_expected_mode==1?36u:1u)&&!o.status_visible[0]&&!o.status_visible[1]&&
                  !o.status_periodic&&!o.status_movement&&o.hud_visible,"source status completion restores original state and HUD");
            if(o.status_story_expected_mode!=1)Check(o.status_hp==hp,"source Repeat success avoids damage");
            capture(output/"status-story-complete.rgba");stage=3;break;
        case 3:
            Check(o.scene&&o.player_scene_ready&&!o.loading&&!o.status_mode,"source status returns to usable scene");
            if(++settled<30)break;
            if(o.status_story_pending_fades)break;
            Check(o.status_story_fade_retirements>=1u,"source Monster fade completes through the original creating owner");
            {std::ofstream result(output/"gameplay.json");result<<"{\"status\":\"passed\",\"scope\":\"actual source monster script status UI\","
                "\"source_function\":"<<std::quoted(o.status_story_function)<<",\"mode\":"<<o.status_story_expected_mode<<",\"inputs\":"<<presses
                <<",\"original_monster_script_entry_verified\":true,\"bounded_contact_positioning\":true,\"script_called_directly\":false,"
                "\"scene_settled_frames\":"<<settled<<",\"final_area\":"<<std::quoted(o.area)<<",\"source_crossings\":"<<crossings
                <<",\"bounded_doorway_positioning\":"<<(crossings?"true":"false")<<",\"retired_monster_objects\":"<<o.status_story_fade_retirements
                <<",\"natural_full_route\":false,\"all_ui_migrated\":false}";
             Check(bool(result),"status source receipt written");return true;}
        }
        return false;
    }
};
}
