#pragma once
#include <cstdint>
#include <functional>
#include <string_view>
namespace pal4::portable {
// Callbacks borrow the live camera/control owners for the entire task.
struct MachineCameraServices {
 std::function<bool(std::string_view)> start_all;
 std::function<bool()> playing;
 std::function<std::uint32_t()> control_state,camera_mode;
 std::function<void(std::uint32_t)> set_control_state,set_camera_mode;
 std::function<void()> auto_seek;
};
class MachineCameraRuntime {
public:
 explicit MachineCameraRuntime(MachineCameraServices);
 bool Start(std::string_view filename,bool auto_seek);
 bool Update();
 void Seek();
 void Cancel();
private:MachineCameraServices s_;std::uint32_t control_{},mode_{};bool running_{},seek_{};
};
}
