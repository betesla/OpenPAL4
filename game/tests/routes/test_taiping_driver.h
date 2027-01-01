#pragma once

#include "../../app/sdl/mainline_waypoint_input.h"
#include <cstdint>
#include <istream>
#include <string_view>

namespace pal4::sdl_game {
// Hidden-test input only. The caller supplies the selected GOB from the live
// interaction scan and sends confirm through its ordinary SDL input path.
struct TaipingObservation {
    std::string_view world,scene,selected;
    std::int32_t story{};
    float x{},z{},yaw{};
    bool scene_ready{},control{},script_idle{},modal{},combat{},dialog{};
    bool camera_relative{};
    std::array<float,3> camera_right{},camera_forward{};
    bool normal_combat_driver{};
};
struct TaipingInput {
    pal4::graphics::test::MainlineInput movement{};
    bool done{},failed{},dialog_confirm{};
    std::string_view boundary;
    std::size_t waypoint{};
};
class TaipingDriver {
public:
    TaipingDriver(std::istream& first,std::istream& second):waypoints_(first),exit_(second) {}
    TaipingInput Sample(const TaipingObservation& o) {
        TaipingInput result;
        if(done_){result.done=true;result.boundary="q02_ready";return result;}
        if(failed_){result.failed=true;result.boundary="taiping_guard_failed";return result;}
        if(o.combat){
            if(o.normal_combat_driver){suspended_=true;result.boundary="combat_handoff";return result;}
            failed_=true;result.failed=true;result.boundary="combat_requires_normal_driver";return result;
        }
        if(suspended_ && o.scene_ready && o.control && o.script_idle && !o.modal && !o.dialog &&
           o.world=="M02" && o.story==20200 && o.scene==(saw_second_?"3":"1")){
            suspended_=false;result.boundary="combat_resumed";return result;
        }
        if(o.scene_ready && o.world=="Q02" && saw_second_){
            if(o.scene!="Q02" || (o.story!=20200 && o.story!=20300)){
                failed_=true;result.failed=true;result.boundary="unexpected_taiping_story";return result;
            }
            if(o.story==20300 && o.control && o.script_idle && !o.modal){done_=true;result.done=true;result.boundary="q02_ready";}
            else {result.boundary="q02_waiting_for_control";if(o.dialog && ++dialog_frames_%30u==0u)result.dialog_confirm=true;}
            return result;
        }
        if(!o.scene_ready)return result;
        if(++frames_>24000u){failed_=true;result.failed=true;result.boundary="taiping_input_budget";return result;}
        if(o.world=="M02" && o.scene=="3" && sent_ && o.story==20200){
            if(!saw_second_){saw_second_=true;result.boundary="m02_3_arrived";return result;}
            if(o.dialog && ++dialog_frames_%30u==0u)result.dialog_confirm=true;
            if(!o.control || !o.script_idle || o.modal)return result;
            result.movement=o.camera_relative?exit_.SampleCamera(o.x,o.z,o.camera_right,o.camera_forward):exit_.Sample(o.x,o.z,o.yaw);result.waypoint=exit_.Next();
            if(exit_.Finished()){failed_=true;result.failed=true;result.boundary="q02_exit_not_crossed";}
            return result;
        }
        if(o.world!="M02" || o.scene!="1" || o.story!=20200){
            failed_=true;result.failed=true;result.boundary="unexpected_scene_or_story";return result;
        }
        if(sent_){
            // A prior input can be lost at the transition between drivers.
            // Retry only while the same live object remains selected and the
            // scene is still idle; never issue another press during its script.
            if(o.control && o.script_idle && !o.modal && o.selected=="LinkObj01" && ++retry_frames_>=30u){
                retry_frames_=0;
                if(++presses_>3u){failed_=true;result.failed=true;result.boundary="linkobj01_no_response";return result;}
                result.movement.confirm=true;result.boundary="linkobj01_retry";
            }
            return result;
        }
        if(!o.control || !o.script_idle || o.modal)return result;
        // Never activate the nearest unrelated object, even if within range.
        if(o.selected=="LinkObj01"){
            sent_=true;presses_=1;result.movement.confirm=true;result.boundary="linkobj01_confirm";return result;
        }
        result.movement=o.camera_relative?waypoints_.SampleCamera(o.x,o.z,o.camera_right,o.camera_forward):waypoints_.Sample(o.x,o.z,o.yaw);
        result.waypoint=waypoints_.Next();
        if(waypoints_.Finished() && ++selection_wait_>120u){
            failed_=true;result.failed=true;result.boundary="linkobj01_not_selected";
        }
        return result;
    }
private:
    pal4::graphics::test::MainlineWaypointInput waypoints_;
    pal4::graphics::test::MainlineWaypointInput exit_;
    std::uint32_t frames_{},dialog_frames_{},selection_wait_{},retry_frames_{},presses_{};
    bool sent_{},saw_second_{},done_{},failed_{},suspended_{};
};
}
