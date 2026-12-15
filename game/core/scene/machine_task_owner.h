#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include "core/scene/machine_move_runtime.h"
#include "core/scene/machine_control_runtime.h"
#include "core/scene/machine_camera_runtime.h"
#include "core/scene/machine_script_runtime.h"
#include "core/scene/machine_quake_runtime.h"

namespace pal4 {
struct BinaryXmlNode;
class ScriptObjectTaskRuntime;
class IGobMachineInventoryRuntime;
}
namespace pal4::portable {
class ObjectMemory;
class TaskStateViews;
class MachineActionRuntime;
class MachineRewardRuntime;
class EffectPlayback;

struct MachineTriggerServices {
    std::string arena, scene;
    std::function<void(std::uint32_t)> game_event;
    std::function<void(std::array<float,3>)> set_position, set_rotation;
    std::function<std::array<float,3>()> frame_forward;
    std::function<std::array<float,3>(std::array<float,3>)> compose_frame_rotation;
    std::function<void(pal4::MoveTaskEffectHandle)> effect_parent_to_frame;
    EffectPlayback* effects{};
    std::function<std::array<float,3>()> effect_position;
    std::function<std::uint32_t(std::string_view)> find_touch_target;
    std::function<void(std::uint32_t,std::array<float,3>)> touch_target;
    std::function<bool(std::uint32_t)> touch_target_done,touch_target_visible;
    std::function<float(float,float)> random_wait;
    MachineMoveAudioServices move_audio;
    MachineControlServices control;
    MachineCameraServices camera;
    MachineScriptServices script;
    MachineQuakeServices quake;
    std::function<std::uint32_t(std::string_view)> active_find;
    std::function<void(std::uint32_t)> active_remove,active_add;
    std::function<void(std::uint32_t,std::uint32_t)> active_control;
    MachineTriggerServices(std::string a,std::string s,std::function<void(std::uint32_t)> event,
        std::function<void(std::array<float,3>)> position={},std::function<void(std::array<float,3>)> rotation={})
        :arena(std::move(a)),scene(std::move(s)),game_event(std::move(event)),
         set_position(std::move(position)),set_rotation(std::move(rotation)){}
};

// Owns actual task images/lifecycles for shared Machine builder/trigger.
// Borrows the creating Machine image, its two constructed typed containers,
// original machine XML subtree and real action/reward/inventory services.
// Current factory capabilities: action3 and rewards7/8/9. Other known task
// kinds reject explicitly; this is not a static substitute for LocalFloat.
class MachineTaskOwner final {
public:
    MachineTaskOwner(ObjectMemory&, TaskStateViews&, ScriptObjectTaskRuntime&,
                     std::uint32_t owner, const pal4::BinaryXmlNode& machine,
                     MachineActionRuntime&, MachineRewardRuntime&,
                     pal4::IGobMachineInventoryRuntime&, MachineTriggerServices);
    ~MachineTaskOwner();
    MachineTaskOwner(const MachineTaskOwner&) = delete;
    MachineTaskOwner& operator=(const MachineTaskOwner&) = delete;
    std::uint32_t Build();
    // Preserves the original raw return, including marker4's event-name cleanup
    // result. Use the actual Machine running/use fields to observe a start;
    // this return is not a portable success boolean.
    std::uint32_t Trigger();
    // Retains the Machine-owned pointer array capacity and container sentinels.
    // Also retires tasks orphaned by a partly completed build. Does not clear
    // failure poison or replay a partially granted reward/event.
    void Clear();
    bool Failed() const;
    std::size_t LiveTasks() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
