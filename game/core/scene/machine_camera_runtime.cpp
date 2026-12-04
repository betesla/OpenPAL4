#include "core/scene/machine_camera_runtime.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
MachineCameraRuntime::MachineCameraRuntime(MachineCameraServices s):s_(std::move(s)){if(!s_.start_all||!s_.playing||!s_.control_state||!s_.camera_mode||!s_.set_control_state||!s_.set_camera_mode||!s_.auto_seek)throw std::invalid_argument("Machine camera services incomplete");}
bool MachineCameraRuntime::Start(std::string_view name,bool seek){if(running_)throw std::logic_error("Machine camera already running");if(!s_.start_all(name))return false;control_=s_.control_state();mode_=s_.camera_mode();seek_=seek;s_.set_control_state(0);s_.set_camera_mode(0);running_=true;return true;}
bool MachineCameraRuntime::Update(){if(!running_)return true;if(s_.playing())return false;s_.set_control_state(control_);s_.set_camera_mode(mode_);if(seek_)s_.auto_seek();running_=false;return true;}
void MachineCameraRuntime::Seek(){s_.auto_seek();}
void MachineCameraRuntime::Cancel(){if(running_){s_.set_control_state(control_);s_.set_camera_mode(mode_);running_=false;}}
}
