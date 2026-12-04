#include "core/scene/machine_start_rollback_runtime.h"

#include "core/scene/gob_machine.h"
#include "core/scene/gob_machine_control.h"
#include "core/scene/gob_machine_task_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/tasks/task_pointer_collection.h"

#include <bit>
#include <map>
#include <span>
#include <stdexcept>
#include <utility>

namespace pal4::portable {

struct MachineStartRollbackRuntime::Impl final : IStartTaskSpawnRuntime,
    IRollbackTaskRuntime, IStoredTransformTaskRuntime, IGobMachineStartRuntime {
    struct Image {
        GomTaskBaseState base;
        std::array<std::uint32_t, 9> tail{};
        std::int32_t kind{};
        bool registered{};
    };

    ObjectMemory& memory;
    TaskStateViews& views;
    ScriptObjectTaskRuntime& tasks;
    GomTaskBase base;
    const std::uint32_t owner;
    MachineStartRollbackServices services;
    std::map<std::uint32_t, std::unique_ptr<Image>> images;

    struct Life final : IScriptTaskLifecycle {
        Impl& host;
        explicit Life(Impl& owner) : host(owner) {}
        void Delete(std::uint32_t task, std::uint32_t flags) override {
            if (flags != 1) throw std::logic_error("Machine Start/Rollback delete flags");
            host.Destroy(task);
        }
        void Begin(std::uint32_t task) override {
            const auto kind = host.images.at(task)->kind;
            if (kind == 16) (void)StartTask::Enter(task, host);
            else if (kind == 6) (void)RollbackTask::Enter(task, host);
            else (void)StoredTransformTask::Apply(task, host);
        }
        void Tick(std::uint32_t task, float) override {
            if (host.images.at(task)->kind == 16) (void)StartTask::Update(task, host);
        }
        bool IsDurationComplete(std::uint32_t task) override {
            return host.images.at(task)->kind != 16 || host.ReadByte(task + 0x3c) != 0;
        }
        std::optional<bool> IsWaitComplete(std::uint32_t task) override {
            const auto kind = host.images.at(task)->kind;
            if (kind == 6) return RollbackTask::WaitUntilSiblingsDone(task, host);
            if (kind == -1) return StoredTransformTask::IsWaitComplete(task, host);
            return std::nullopt;
        }
        // Original Finish slot does not dispatch reverse.
        void Finish(std::uint32_t) override {}
    };
    std::shared_ptr<Life> life;

    Impl(ObjectMemory& m, TaskStateViews& v, ScriptObjectTaskRuntime& t,
         std::uint32_t object, MachineStartRollbackServices inputs)
        : memory(m), views(v), tasks(t), base(t), owner(object),
          services(std::move(inputs)), life(std::make_shared<Life>(*this)) {
        if (!owner || !services.set_position || !services.set_rotation ||
            !services.reverse_other || !services.start_task_run)
            throw std::invalid_argument("incomplete Machine Start/Rollback services");
    }

    std::uint32_t Primary() const { return owner + GobMachine::kPrimaryTasksOffset; }
    std::uint32_t Context() const { return owner + GobMachine::kContextTasksOffset; }

    std::uint32_t AllocateMemory(std::uint32_t size) override {
        static_assert(offsetof(Image, kind) == 0x60);
        if (size != 0x40 && size != 0x44 && size != 0x60)
            throw std::invalid_argument("foreign Machine task allocation size");
        auto image = std::make_unique<Image>();
        auto bytes = std::as_writable_bytes(std::span(image.get(), 1));
        const auto task = memory.MapBorrowedBytes(bytes.first(size));
        try {
            auto& state = image->base;
            images.emplace(task, std::move(image));
            views.BindTask(task, state);
        } catch (...) {
            memory.UnmapBorrowed(task);
            images.erase(task);
            throw;
        }
        return task;
    }

    void FreeMemory(std::uint32_t task) override {
        if (images.at(task)->registered) throw std::logic_error("free of registered Machine task");
        views.UnbindTask(task);
        memory.UnmapBorrowed(task);
        images.erase(task);
    }

    void Register(std::uint32_t task, std::int32_t kind) {
        auto& image = *images.at(task);
        tasks.RegisterTask(task, life);
        image.kind = kind;
        image.registered = true;
    }

    std::uint32_t Create(std::int32_t kind) {
        const auto size = kind == 16 ? 0x60u : kind == 6 ? 0x44u : 0x40u;
        if (kind != 16 && kind != 6 && kind != -1)
            throw std::invalid_argument("foreign Machine Start/Rollback kind");
        const auto task = AllocateMemory(size);
        try {
            if (kind == 16) (void)StartTask::Construct(task, *this);
            else if (kind == 6) (void)RollbackTask::Construct(task, *this);
            else (void)StoredTransformTask::Construct(task, *this);
            Register(task, kind);
        } catch (...) {
            FreeMemory(task);
            throw;
        }
        return task;
    }

    void Destroy(std::uint32_t task) {
        auto& image = *images.at(task);
        if (image.kind == 16) (void)StartTask::Destruct(task, *this);
        else if (image.kind == -1) (void)StoredTransformTask::Destruct(task, *this);
        else {
            WriteWord(task, 0x8486fcu);
            WriteWord(task + 0x3cu, 0u);
            WriteWord(task + 0x40u, 0u);
            (void)BaseDestruct(task);
        }
        image.registered = false;
        FreeMemory(task);
    }

    void BaseConstruct(std::uint32_t task) override { (void)base.Construct(views.TaskStateAt(task)); }
    std::uint32_t BaseDestruct(std::uint32_t task) override { return base.Destroy(views.TaskStateAt(task)); }
    std::uint32_t ReadWord(std::uint32_t address) override { return memory.ReadDword(address); }
    std::uint8_t ReadByte(std::uint32_t address) override { return memory.ReadByte(address); }
    void WriteWord(std::uint32_t address, std::uint32_t value) override { memory.WriteDword(address, value); }
    void WriteByte(std::uint32_t address, std::uint8_t value) override { memory.WriteByte(address, value); }

    void SetOwnerPosition(std::uint32_t object, const MoveTaskVector& value, std::uint32_t mode) override {
        if (object != owner || mode) throw std::logic_error("foreign Machine Start position");
        services.set_position(value);
    }
    void SetOwnerRotation(std::uint32_t object, const MoveTaskVector& value, std::uint32_t mode) override {
        if (object != owner || mode) throw std::logic_error("foreign Machine Start rotation");
        services.set_rotation(value);
    }

    void CleanupCollection(std::uint32_t context) override {
        if (context != Context()) throw std::logic_error("foreign Machine Rollback context");
        (void)tasks.ClearTaskContainer(context);
    }
    void NotifyPrevious(std::uint32_t previous) override { NotifyPreviousTask(previous); }
    void NotifyPreviousTask(std::uint32_t previous) override {
        const auto it = images.find(previous);
        if (it == images.end()) services.reverse_other(previous);
        else if (it->second->kind == 16) (void)StartTask::SpawnFollowup(previous, *this);
    }
    bool SiblingComplete(std::uint32_t task) override { return tasks.IsDurationComplete(task); }
    bool WaitComplete(std::uint32_t task) override { return base.IsWaitComplete(views.TaskStateAt(task)); }

    void ApplyStoredTransform(std::uint32_t object, const std::array<std::uint32_t,3>& zero) override {
        if (object != owner || zero != std::array<std::uint32_t,3>{})
            throw std::logic_error("foreign Machine StoredTransform invocation");
        (void)GobMachine::StartAndSaveTransform(object, *this);
    }
    void StartTaskRun(std::uint32_t object) override { services.start_task_run(object); }
    void MarkEventProcessed(std::uint32_t event) override {
        if (event != Primary()) throw std::logic_error("foreign Machine primary wait");
        (void)tasks.BeginWaiting(event);
    }

    void AddReverseTask(std::uint32_t context, std::uint32_t task, std::uint32_t timing) override {
        if (context != Context()) throw std::logic_error("foreign Machine reverse context");
        Register(task, 16);
        tasks.AddTask(context, task, "",
            {ReadWord(timing), std::bit_cast<float>(ReadWord(timing + 4)),
             std::bit_cast<float>(ReadWord(timing + 8))});
    }
    void InsertOwnerTask(std::uint32_t collection, std::uint32_t task) override {
        if (collection != owner + 0x2a0 || !images.at(task)->registered)
            throw std::logic_error("foreign Machine Start/Rollback pointer append");
        TaskPointerCollection::Append(collection, task, tasks);
    }
    void AppendHelperOwnerTask(std::uint32_t collection, std::uint32_t task) override {
        InsertOwnerTask(collection, task);
    }
    std::uint32_t ConstructHelperTask(std::uint32_t task) override {
        (void)StoredTransformTask::Construct(task, *this);
        Register(task, -1);
        return task;
    }
    void AddHelperTask(std::uint32_t context, std::uint32_t task,
                       std::uint32_t mode, std::uint32_t wait, std::uint32_t expect) override {
        if (context != Context() || images.at(task)->kind != -1)
            throw std::logic_error("foreign Machine helper context/kind");
        tasks.AddTask(context, task, "",
            {mode, std::bit_cast<float>(wait), std::bit_cast<float>(expect)});
    }
    void SetHelperOwner(std::uint32_t helper, std::uint32_t object) override {
        if (object != owner || images.at(helper)->kind != -1)
            throw std::logic_error("foreign Machine helper owner/kind");
        (void)StoredTransformTask::SetOwner(helper, object, *this);
    }
    void MarkProcessed(std::uint32_t context) override {
        if (context != Context()) throw std::logic_error("foreign Machine context wait");
        (void)tasks.BeginWaiting(context);
    }
};

MachineStartRollbackRuntime::MachineStartRollbackRuntime(ObjectMemory& memory, TaskStateViews& views,
    ScriptObjectTaskRuntime& tasks, std::uint32_t owner, MachineStartRollbackServices services)
    : impl_(std::make_unique<Impl>(memory, views, tasks, owner, std::move(services))) {}

MachineStartRollbackRuntime::~MachineStartRollbackRuntime() { ClearOrphans(); }

std::uint32_t MachineStartRollbackRuntime::Create(std::int32_t kind) { return impl_->Create(kind); }

void MachineStartRollbackRuntime::Initialize(std::uint32_t task, const GobMachineTaskDefinition& d) {
    auto& h = *impl_;
    if (h.images.at(task)->kind != d.type) throw std::logic_error("Machine task kind mismatch");
    if (d.type == 16) {
        const auto f = [&](std::size_t index) { return std::get<float>(d.parameters.at(index).value); };
        (void)StartTask::Initialize(task, h.owner, {f(0), f(1), f(2)}, {f(3), f(4), f(5)}, h.Context(), h);
    } else if (d.type == 6) {
        h.WriteWord(task + 0x3c, h.owner);
        h.WriteWord(task + 0x40, h.Context());
    } else throw std::logic_error("Machine helper requires SetHelperOwner");
}

bool MachineStartRollbackRuntime::Owns(std::uint32_t task) const { return impl_->images.contains(task); }
void MachineStartRollbackRuntime::Reverse(std::uint32_t task) {
    if (!Owns(task)) throw std::logic_error("foreign Machine Start/Rollback reverse");
    impl_->NotifyPreviousTask(task);
}
void MachineStartRollbackRuntime::ClearOrphans() {
    while (!impl_->images.empty()) {
        const auto task = impl_->images.begin()->first;
        if (impl_->images.begin()->second->registered) impl_->tasks.DeleteTask(task, 1);
        else impl_->FreeMemory(task);
    }
}
IStartTaskSpawnRuntime& MachineStartRollbackRuntime::SpawnRuntime() { return *impl_; }

} // namespace pal4::portable
