#pragma once
#include "core/scene/machine_move_runtime.h"
#include "core/scripting/script_task.h"

namespace pal4::portable {

struct MachineScriptServices {
    std::function<bool()> actor_control_active, script_system_busy, script_path_active;
    // Bare CSB function name in the Machine's scene world. Push owns the
    // package load and stack insertion and returns true on successful insertion.
    std::function<bool(std::string_view)> contains, push;
    MachineMoveSpawnCallbacks spawn;
};

// MachineTaskOwner owns the mapped 0x5c image, TaskStateViews registration,
// and lifecycle. This adapter borrows the existing GOM and text runtime.
class MachineScriptRuntime final {
public:
    MachineScriptRuntime(MachineMoveServices&, MachineScriptServices);
    ~MachineScriptRuntime();
    void Construct(std::uint32_t task);
    void Initialize(std::uint32_t task, std::uint32_t owner, std::uint32_t function,
                    std::uint32_t wait, std::uint32_t context);
    void Destruct(std::uint32_t task);
    std::uint8_t Enter(std::uint32_t task);
    std::uint8_t Update(std::uint32_t task);
    std::uint8_t SpawnFollowup(std::uint32_t task);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
