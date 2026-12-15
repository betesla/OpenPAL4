#pragma once
#include "native_smoke_observation.h"
#include "ui/game/system_menu_view.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <cmath>
#include <iomanip>
#include <stdexcept>

namespace pal4::rmlui::test {
// Exercise preferences through real input, then verify a cold reader and view.
class NativeSettingsPersistenceSmoke final {
    unsigned stage_{}, due_{}, scene_frames_{};
    bool read_only_,audio_mode_;
    unsigned verified_audio_{};
    std::array<float,3> expected_audio_{},after_audio_{};
    unsigned choice_{}, verified_choices_{};
    std::array<unsigned,4> desired_{}, expected_{};
    static constexpr std::array<unsigned,10> Words{1,1,1,3,3,0,0,0,2,2};
    static constexpr std::array<unsigned,10> Values{0,1,2,0,1,1,0,2,1,0};
    static unsigned Choice(unsigned word,unsigned value){
        for(unsigned i=0;i<Words.size();++i)if(Words[i]==word&&Values[i]==value)return i;
        throw std::runtime_error("settings invalid model choice");
    }
    static void CheckSelection(const portable::SystemMenuSnapshot& snapshot,const std::array<unsigned,4>& values){
        for(unsigned i=0;i<Words.size();++i)
            Check(snapshot.option_selected[i]==(values[Words[i]]==Values[i]),"settings exclusive view/model choice");
    }
    std::array<unsigned,4> before_{}, after_{};
    std::array<float,3> audio_{};
    static void CheckAudio(const NativeSmokeObservation& o,const portable::SystemMenuSnapshot& view,const std::array<float,3>& expected){
        Check(o.system_master_volume==0,"automated audio test keeps actual Miles master muted");
        for(unsigned i=0;i<3;++i)Check(std::abs(o.system_audio_levels[i]-expected[i])<.0001f,"settings expected audio model");
        for(unsigned i=0;i<2;++i)Check(std::abs(view.slider_values[i]-(1-expected[i]))<.0001f,"settings inverse slider/model");
        Check(std::abs(o.system_music_volume-expected[0])<.0001f&&!o.system_music_stream_volumes.empty(),"settings actual music pipeline");
        for(const auto& levels:o.system_music_stream_volumes)for(auto level:levels)Check(std::abs(level-expected[0])<.0001f,"settings actual Miles stream volume");
        Check(std::abs(o.system_sample_volume-expected[1])<.0001f,"settings actual SFX sample volume");
    }
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    static void CheckGeometry(HWND window,const std::array<float,4>& modern,const std::array<float,4>& source){
        RECT client{};Check(GetClientRect(window,&client)&&client.right>0&&client.bottom>0,"settings geometry client");
        const auto tolerance=1.f/std::min(client.right/800.f,client.bottom/600.f)+.02f;
        for(unsigned i=0;i<4;++i)Check(std::abs(modern[i]-source[i])<=tolerance,"settings geometry uses source design coordinates");
    }
    static void Click(HWND window,const std::array<float,4>& box){
        RECT client{};Check(GetClientRect(window,&client)&&client.right>0&&client.bottom>0,"settings client");
        const auto scale=std::min(client.right/800.f,client.bottom/600.f);
        const auto x=int((client.right-800*scale)/2+(box[0]+box[2]/2)*scale);
        const auto y=int((client.bottom-600*scale)/2+(box[1]+box[3]/2)*scale);
        const auto point=MAKELPARAM(x,y);
        Check(PostMessageW(window,WM_MOUSEMOVE,0,point)&&PostMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,point)&&
              PostMessageW(window,WM_LBUTTONUP,0,point),"settings source pointer input");
    }
public:
    explicit NativeSettingsPersistenceSmoke(bool read_only,bool audio=false):read_only_(read_only),audio_mode_(audio){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        Check(o.presentation,"settings presentation");
        if(frame%30==0){std::ofstream progress(output/"settings-progress.json");progress<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<'}';}
        if(frame<due_)return false;due_=frame+2;
        const auto key=[&](unsigned code,unsigned scan){QueueSmokeKey(o.window,code,scan);};
        auto& ui=*o.presentation;
        if(ui.TutorialVisible()){key(VK_ESCAPE,1);return false;}
        const auto view=ui.SystemMenu();
        if(stage_==0&&o.scene&&o.game_state==1){key(VK_F7,65);stage_=1;}
        else if(stage_==1&&o.game_state==2){
            if(view&&ui.SystemMenuVisible()&&!view->Snapshot().storage)stage_=2;
            else key(VK_ESCAPE,1);
        }else if(stage_==2&&view&&ui.SystemMenuVisible()){
            Check(!view->Snapshot().storage&&!view->Snapshot().options,"settings main page");
            Check(o.system_geometry_valid,"settings original XML geometry available");
            for(unsigned i=0;i<4;++i)CheckGeometry(o.window,view->ButtonRectangle(i),o.system_original_buttons[i]);
            Click(o.window,view->ButtonRectangle(2));stage_=3;
        }else if(stage_==3&&view&&view->Snapshot().options){
            before_=o.system_option_words;audio_=o.system_audio_levels;
            Check(before_[0]<3&&before_[1]<3&&before_[2]<2&&before_[3]<2,"settings valid preferences");
            if(!audio_mode_||!read_only_)Check(audio_[0]==0&&audio_[1]==0&&audio_[2]==0,"settings initial silent levels");
            expected_audio_=audio_;
            for(unsigned i=0;i<10;++i)CheckGeometry(o.window,view->OptionRectangle(i),o.system_original_options[i]);
            for(unsigned i=0;i<2;++i)CheckGeometry(o.window,view->SliderRectangle(i),o.system_original_sliders[i]);
            CheckSelection(view->Snapshot(),before_);
            expected_=before_;desired_=before_;
            if(!read_only_&&!audio_mode_)for(unsigned i=0;i<4;++i)desired_[i]=(before_[i]+1)%(i<2?3u:2u);
            capture(output/"settings-options-before.rgba");stage_=4;
        }else if(stage_==4&&view&&view->Snapshot().options){
            Check(o.system_option_words==expected_,"settings actual callback changes only expected model word");
            CheckSelection(view->Snapshot(),expected_);
            if(audio_mode_){
                CheckAudio(o,view->Snapshot(),expected_audio_);
                if(!read_only_&&verified_audio_<5){
                    if(verified_audio_==0){auto box=view->SliderRectangle(0);box[0]+=box[2]-2;box[2]=1;Click(o.window,box);expected_audio_[0]=.01f;}
                    else if(verified_audio_==1){key(VK_RIGHT,205);expected_audio_[0]=.11f;}
                    else if(verified_audio_==2)key(VK_DOWN,208);
                    else{Check(view->Snapshot().slider_highlighted[1],"settings SFX keyboard focus");key(VK_RIGHT,205);expected_audio_[1]+= .1f;expected_audio_[2]=expected_audio_[1];}
                    ++verified_audio_;return false;
                }
                after_=o.system_option_words;after_audio_=o.system_audio_levels;
                Check(after_==before_,"audio controls preserve non-audio options");
                capture(output/"settings-options-after.rgba");key(VK_ESCAPE,1);stage_=5;return false;
            }
            Check(o.system_audio_levels==audio_,"settings audio unchanged");
            // Verify each of the ten source buttons, then commit a different
            // value in every group. Each click is observed before the next.
            if(!read_only_&&verified_choices_<14){
                choice_=verified_choices_<10?verified_choices_:Choice(verified_choices_-10,desired_[verified_choices_-10]);
                expected_[Words[choice_]]=Values[choice_];
                Click(o.window,view->OptionRectangle(choice_));++verified_choices_;
            }else{
                after_=o.system_option_words;
                Check(after_==desired_,"settings final preferences");
                capture(output/"settings-options-after.rgba");key(VK_ESCAPE,1);stage_=5;
            }
        }else if(stage_==5){
            if(o.game_state==2)key(VK_ESCAPE,1);
            else if(o.scene&&o.game_state==1)stage_=6;
        }else if(stage_==6&&o.scene&&o.game_state==1){
            if(++scene_frames_<5)return false;
            std::ofstream report(output/"gameplay.json");
            report<<std::setprecision(9)<<"{\"status\":\"passed\",\"scope\":\""<<(audio_mode_?"actual System audio preference and close":"actual System preference and close")<<"\",\"read_only\":"<<(read_only_?"true":"false")
                  <<",\"before\":[";for(unsigned i=0;i<4;++i){if(i)report<<',';report<<before_[i];}
            report<<"],\"after\":[";for(unsigned i=0;i<4;++i){if(i)report<<',';report<<after_[i];}
            report<<"],\"verified_choices\":"<<verified_choices_<<",\"selected_option\":"<<choice_<<",\"ordinary_input\":true,\"audio_unchanged\":"<<(audio_mode_?"false":"true");
            if(audio_mode_){report<<",\"verified_audio_actions\":"<<verified_audio_<<",\"audio_before\":[";for(unsigned i=0;i<3;++i)report<<(i?",":"")<<audio_[i];report<<"],\"audio_after\":[";for(unsigned i=0;i<3;++i)report<<(i?",":"")<<after_audio_[i];report<<"],\"live_miles_levels_verified\":true";}
            report<<",\"scene_returned\":true,\"all_ui_migrated\":false,\"full_game_teardown\":false}";
            Check(bool(report),"settings preference receipt");return true;
        }
        return false;
    }
};
} // namespace pal4::rmlui::test
