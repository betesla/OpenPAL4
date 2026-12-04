#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {class ScriptObjectTaskRuntime;}
namespace pal4::portable {
class ObjectMemory;
struct MachineFrameServices {
    std::function<void(float)> base_frame,animation;
    std::function<std::uint32_t()> trigger;
    std::function<void()> readd_active;
    std::function<std::uint32_t()> refresh_minimap;
};
// Borrows a real constructed Machine image, its two actual task containers and
// creating services. Task factories/config/trigger policy remain with that owner.
class MachineFrame final {
public:
    MachineFrame(ObjectMemory&,std::uint32_t object,ScriptObjectTaskRuntime&,MachineFrameServices);
    ~MachineFrame();
    MachineFrame(const MachineFrame&)=delete;
    MachineFrame& operator=(const MachineFrame&)=delete;
    std::uint32_t Advance(float seconds);
    bool Failed()const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
