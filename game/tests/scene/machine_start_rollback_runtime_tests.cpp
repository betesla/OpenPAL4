#include "core/scene/gob_machine_task_runtime.h"
#include "core/scene/machine_start_rollback_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/tasks/task_pointer_collection.h"

#include <array>
#include <bit>
#include <span>
#include <stdexcept>
#include <vector>

using namespace pal4;
using namespace pal4::portable;

namespace {
void Check(bool condition, const char* error) {
    if (!condition) throw std::logic_error(error);
}

struct MachineImage {
    std::array<std::byte, 0x258> data{};
    GomTaskContainerState primary{};
    GomTaskContainerState context{};
    std::array<std::byte, 0x38> tail{};
};
static_assert(offsetof(MachineImage, context) == 0x268);
} // namespace

int main() {
    ObjectMemory memory;
    TaskStateViews views(memory);
    ScriptObjectTaskRuntime tasks(memory, views);
    MachineImage image;
    const auto owner = memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image, 1)));
    const auto primary = owner + 0x258;
    const auto context = owner + 0x268;
    const auto pointers = owner + 0x2a0;
    views.BindContainer(primary, image.primary);
    views.BindContainer(context, image.context);
    tasks.InitializeTaskContainer(primary);
    tasks.InitializeTaskContainer(context);
    const auto store = [&](std::uint32_t address, const MoveTaskVector& value) {
        memory.WriteDword(address, std::bit_cast<std::uint32_t>(value.x));
        memory.WriteDword(address + 4, std::bit_cast<std::uint32_t>(value.y));
        memory.WriteDword(address + 8, std::bit_cast<std::uint32_t>(value.z));
    };

    std::vector<float> changes;
    unsigned restarts = 0;
    {
        MachineStartRollbackRuntime runtime(memory, views, tasks, owner, {
            [&](const MoveTaskVector& pose) { changes.push_back(pose.x); store(owner + 0xac, pose); },
            [&](const MoveTaskVector& pose) { changes.push_back(pose.x); store(owner + 0xa0, pose); },
            [](std::uint32_t) { throw std::logic_error("unexpected foreign reverse"); },
            [&](std::uint32_t id) {
                Check(id == owner, "helper owner identity");
                Check(image.context.count == 2, "helper kept the reverse queue live");
                ++restarts;
                // Match the primary queue and pointer-range ownership of BuildAndStartTaskRun.
                (void)tasks.ClearTaskContainer(primary);
                memory.WriteDword(pointers + 8, memory.ReadDword(pointers + 4));
            }
        });

        const auto start = runtime.Create(16);
        const auto rollback = runtime.Create(6);
        const auto stale = runtime.Create(-1);
        tasks.AddTask(primary, start, "start", {1, 0.f, 0.f});
        tasks.AddTask(primary, rollback, "rollback", {1, 0.f, 0.f});
        tasks.AddTask(context, stale, "", {1, 0.f, 0.f});
        runtime.Initialize(start, {16, 1, 0.f, 0.f,
            {{"x", 1.f}, {"y", 2.f}, {"z", 3.f}, {"rx", 4.f}, {"ry", 5.f}, {"rz", 6.f}}});
        runtime.Initialize(rollback, {6, 1, 0.f, 0.f, {}});
        TaskPointerCollection::Append(pointers, start, tasks);
        TaskPointerCollection::Append(pointers, rollback, tasks);
        tasks.BeginWaiting(primary);
        tasks.UpdateTaskContainer(primary, .25f);
        Check(changes == std::vector<float>{1.f, 4.f} && runtime.Owns(stale),
              "authored Start before rollback");
        tasks.UpdateTaskContainer(primary, .25f);
        tasks.UpdateTaskContainer(primary, .25f);
        Check(!runtime.Owns(stale) && image.context.count == 2 && !image.context.ready,
              "Rollback removed stale context and published reverse Start/helper");
        const auto begin = memory.ReadDword(pointers + 4);
        Check(memory.ReadDword(pointers + 8) == begin + 8, "reverse pointer range");
        const auto reverse = memory.ReadDword(begin);
        const auto helper = memory.ReadDword(begin + 4);
        Check(reverse != start && memory.ReadDword(reverse) == StartTask::kVtable &&
              memory.ReadDword(helper) == StoredTransformTask::kVtable &&
              memory.ReadDword(reverse + 0x5c) == 0, "reverse images and terminal context");

        for (int step = 0; step < 6; ++step) tasks.UpdateTaskContainer(context, .25f);
        Check(changes == std::vector<float>{1.f, 4.f, 1.f, 4.f} && restarts == 1,
              "reverse pose precedes the stored-transform helper");
        Check(memory.ReadDword(owner + 0x27c) == 1 &&
              memory.ReadDword(owner + 0x288) == std::bit_cast<std::uint32_t>(1.f) &&
              memory.ReadDword(owner + 0x294) == std::bit_cast<std::uint32_t>(4.f),
              "helper saved actual position and rotation");
        Check(tasks.RegisteredTasks() == 0 && image.primary.ready && image.context.ready,
              "retired all queued task images");
        (void)runtime.Create(16);
        runtime.ClearOrphans();
        Check(tasks.RegisteredTasks() == 0, "retired unqueued task image");
    }
    (void)memory.Free(memory.ReadDword(pointers + 4));
    tasks.DestroyTaskContainer(primary);
    tasks.DestroyTaskContainer(context);
    views.UnbindContainer(primary);
    views.UnbindContainer(context);
    memory.UnmapBorrowed(owner);
    Check(memory.AllocationCount() == 0, "released Machine lifecycle objects");
}
