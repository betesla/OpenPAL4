#include "core/session/direction_input.h"
#include "core/session/input_manager_access.h"
#include <stdexcept>
#include <cmath>
#include <utility>

namespace pal4::portable {
namespace {
class ClockRuntime final:public pal4::IInputRuntime {
public:
    explicit ClockRuntime(std::uint32_t time):time_(time) {}
    std::uint32_t TimeMilliseconds() override{return time_;}
    std::int32_t CreateDirectInput(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t&) override{throw std::logic_error("platform input has no DirectInput device");}
    std::int32_t CreateDevice(std::uint32_t,std::uint32_t,std::uint32_t&) override{throw std::logic_error("platform input has no DirectInput device");}
    void SetDataFormat(std::uint32_t,std::uint32_t) override{throw std::logic_error("platform input has no DirectInput device");}
    void SetCooperativeLevel(std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("platform input has no DirectInput device");}
    std::int32_t AcquireDevice(std::uint32_t) override{throw std::logic_error("platform input has no DirectInput device");}
    std::int32_t UnacquireDevice(std::uint32_t) override{throw std::logic_error("platform input has no DirectInput device");}
    std::uint32_t ReleaseDevice(std::uint32_t) override{throw std::logic_error("platform input has no DirectInput device");}
    std::int32_t GetDeviceState(std::uint32_t,std::uint32_t,pal4::InputManager&,std::uint32_t) override{throw std::logic_error("platform input has no DirectInput device");}
    void GetCursorPosition(std::int32_t&,std::int32_t&) override{throw std::logic_error("direction input has no cursor");}
private:std::uint32_t time_;
};
bool Active(const pal4::InputManager& manager,std::uint32_t key) {
    const auto record=0x1878u+(key-28u)*16u;
    return manager.ReadDword(record+12u)>0 && (manager.ReadDword(record)&0xfu)!=0;
}
}
DirectionInput::DirectionInput(){Reset();}
void DirectionInput::Reset() {
    (void)manager_.InitializeState();
    (void)manager_.InitializeKeyboardMappings();
}
void DirectionInput::Sample(float x,float y,std::uint32_t milliseconds) {
    sampled_milliseconds_=milliseconds;
    ClockRuntime clock(milliseconds);
    for(const auto& [key,pressed]:{std::pair{134u,x<-.25f},std::pair{135u,x>.25f},
                                  std::pair{136u,y>.25f},std::pair{137u,y<-.25f}})
        (void)manager_.UpdateKeyOrButtonState(key,pressed,clock);
    for(std::uint32_t index=0;index<pal4::InputManagerAccess::kKeyCodeCount;++index) {
        const auto state=manager_.GetKeyState(pal4::InputManagerAccess::KeyCodeAt(index));
        (void)manager_.UpdateKeyTimingInfo(milliseconds,index,state==1u || state==3u);
    }
}
DirectionButtons DirectionInput::Buttons() const {
    return {Active(manager_,136u),Active(manager_,137u),Active(manager_,134u),Active(manager_,135u)};
}
DirectionInputSnapshot DirectionInput::Snapshot() const {
    const auto key=[this](std::uint32_t code){const auto record=0x1878u+(code-28u)*16u;
        return DirectionKeySnapshot{manager_.GetKeyState(code),manager_.ReadDword(record),manager_.ReadDword(record+12u)};};
    return {sampled_milliseconds_,key(136u),key(137u),key(134u),key(135u)};
}
void DirectionInput::SampleFrame(float x,float y,float elapsed) {
    if(!std::isfinite(elapsed) || elapsed<0)throw std::invalid_argument("invalid direction input elapsed");
    elapsed_milliseconds_+=static_cast<double>(elapsed)*1000.0;
    const auto milliseconds=static_cast<std::uint64_t>(elapsed_milliseconds_);
    Sample(x,y,static_cast<std::uint32_t>(milliseconds));
}
}
