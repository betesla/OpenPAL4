#pragma once

#include "core/tasks/rollback_task.h"
#include "core/tasks/start_task.h"
#include "core/tasks/stored_transform_task.h"

#include <functional>
#include <memory>

namespace pal4 {
struct GobMachineTaskDefinition;
class ScriptObjectTaskRuntime;
}

namespace pal4::portable {
class ObjectMemory;
class TaskStateViews;

struct MachineStartRollbackServices {
    std::function<void(const MoveTaskVector&)> set_position;
    std::function<void(const MoveTaskVector&)> set_rotation;
    // Dispatch a previous task owned by another kind through its reverse slot.
    std::function<void(std::uint32_t)> reverse_other;
    // Rebuild only the primary queue; the invoking helper lives in context.
    std::function<void(std::uint32_t)> start_task_run;
};

// The Machine owner clears both queues before calling ClearOrphans() and
// before destroying this adapter. Other task kinds may enqueue its helper.
class MachineStartRollbackRuntime final {
public:
    MachineStartRollbackRuntime(ObjectMemory&, TaskStateViews&,
        ScriptObjectTaskRuntime&, std::uint32_t owner, MachineStartRollbackServices);
    ~MachineStartRollbackRuntime();

    // Registers lifecycle; the caller adds authored 16/6 to the primary queue.
    // A generated helper (-1) is added to context through SpawnRuntime().
    std::uint32_t Create(std::int32_t kind);
    void Initialize(std::uint32_t task, const GobMachineTaskDefinition&);
    bool Owns(std::uint32_t task) const;
    void Reverse(std::uint32_t task);
    void ClearOrphans();
    IStartTaskSpawnRuntime& SpawnRuntime();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
