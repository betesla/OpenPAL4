#pragma once
#include "core/session/modern_gamepad_input.h"
#include "core/characters/pal_actor_control.h"
#include "core/scene/camera_data.h"
#include <filesystem>
#include <fstream>
#include <cmath>
#include <stdexcept>
#include <bit>
#include <cstdlib>
#include <windows.h>
namespace pal4::test {
// Explicit bounded integration fixture. Never enabled in comparison mode.
// Exercises the same Scene control/movement/collision path as device output;
// SDL acquisition and focus/disconnect are tested independently.
class ModernGamepadSceneProbe {
public:
    explicit ModernGamepadSceneProbe(bool enabled):enabled_(enabled){}
    bool Enabled()const noexcept{return enabled_;}
    const modern::Output* Before(PalActorControlState& control,CameraDataState& camera){
        if(!enabled_ || control.words[0]!=1u || !control.words[1])return nullptr;
        actor_=control.words[1];
        if(frame_==0){start_=Position();start_yaw_=std::bit_cast<float>(camera.At(0x3cu));}
        saved_={control.words[36],control.words[45],control.words[46],*reinterpret_cast<std::uint32_t*>(actor_+0x1a0u)};
        modern::Sample sample;sample.connected=true;
        if(frame_>=1 && frame_<=14)sample.left_y=28000;
        if(frame_>=16 && frame_<=25)sample.right_x=24000;
        if(frame_>=26){sample.left_y=32767;sample.right_x=32767;}
        output_=input_.Update(frame_<26,true,sample,{modern::GamepadInputContext::gameplay},frame_*17);
        active_=true;return &output_;
    }
    void After(PalActorControlState& control,CameraDataState& camera){
        if(!active_)return;active_=false;
        const std::array now{control.words[36],control.words[45],control.words[46],*reinterpret_cast<std::uint32_t*>(actor_+0x1a0u)};
        if(now!=saved_)throw std::runtime_error("modern gamepad leaked speed/mode/animation tuning beyond Scene frame");
        if(frame_==14){moved_=Position();if(Distance(start_,moved_)<.1f)throw std::runtime_error("modern gamepad did not move real Scene player");}
        if(frame_==15)camera_start_=std::bit_cast<float>(camera.At(0x3cu));
        if(frame_==25){camera_end_=std::bit_cast<float>(camera.At(0x3cu));if(std::fabs(camera_end_-camera_start_)<.1f)throw std::runtime_error("modern gamepad camera did not rotate");}
        if(frame_==26)disabled_=Position();
        if(frame_==35){
            const auto final=Position();if(Distance(disabled_,final)>.001f)throw std::runtime_error("OFF still moved Scene player with held virtual stick");
            const auto* target=std::getenv("PAL4_TEST_MODERN_GAMEPAD_SCENE");
            std::ofstream out(target);
            out<<"{\"passed\":true,\"frames\":36,\"movement_distance\":"<<Distance(start_,moved_)<<",\"camera_yaw_before\":"<<camera_start_<<",\"camera_yaw_after\":"<<camera_end_<<",\"disabled_movement_distance\":"<<Distance(disabled_,final)<<",\"temporary_tuning_restored\":true,\"scope\":\"actual Scene integration with synthetic canonical samples; SDL and UI tested separately\"}\n";
            out.close();enabled_=false;PostQuitMessage(0);
        }
        ++frame_;
    }
private:
    std::array<float,3> Position()const{const auto* p=reinterpret_cast<const float*>(actor_+0xacu);return {p[0],p[1],p[2]};}
    static float Distance(const std::array<float,3>& a,const std::array<float,3>& b){return std::hypot(a[0]-b[0],a[2]-b[2]);}
    bool enabled_{},active_{};unsigned frame_{};std::uint32_t actor_{};
    modern::Input input_;modern::Output output_;
    std::array<std::uint32_t,4> saved_{};
    std::array<float,3> start_{},moved_{},disabled_{};
    float start_yaw_{},camera_start_{},camera_end_{};
};
}
