#pragma once

#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/scripting/script_object.h"
#include "core/base/string_buffer.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <unordered_map>

namespace pal4 {

// Address-backed tasks use owned C++ dispatch services, never original EXE
// virtual addresses. The service remains alive until the task is deleted.
class IScriptTaskLifecycle {
public:
    virtual ~IScriptTaskLifecycle() = default;
    virtual void Delete(std::uint32_t task, std::uint32_t flags) = 0;
    virtual void Begin(std::uint32_t task) = 0;
    virtual void Tick(std::uint32_t task, float elapsed) = 0;
    [[nodiscard]] virtual bool IsDurationComplete(std::uint32_t task) = 0;
    virtual void Finish(std::uint32_t task) = 0;
    // A derived vtable+20 may replace the ordinary base wait predicate.
    virtual std::optional<bool> IsWaitComplete(std::uint32_t) { return std::nullopt; }
};

// Storage owns the actual typed states. No integer-to-pointer conversion is
// part of task dispatch; native and logical-address hosts supply these views.
class IScriptTaskStateViews {
public:
    virtual ~IScriptTaskStateViews()=default;
    virtual GomTaskContainerState& ContainerAt(std::uint32_t)=0;
    virtual GomTaskBaseState& TaskStateAt(std::uint32_t)=0;
};

class ScriptObjectTaskRuntime : public IScriptObjectRuntime,
                                        public IGomTaskContainerRuntime,
                                        public IGomTaskBaseRuntime {
public:
    ScriptObjectTaskRuntime(IStringBufferStorageRuntime& memory,IScriptTaskStateViews& views)
        : memory_(memory), views_(views), base_(*this), container_(*this, base_) {}

    void InitializeTaskContainer(std::uint32_t address) override;
    std::uint32_t DestroyTaskContainer(std::uint32_t address) override;
    std::uint32_t ClearTaskContainer(std::uint32_t address);
    std::uint32_t UpdateTaskContainer(std::uint32_t address, float elapsed);
    std::uint32_t BeginWaiting(std::uint32_t address);
    void RegisterTask(std::uint32_t task,
                       std::shared_ptr<IScriptTaskLifecycle> lifecycle);
    void AddTask(std::uint32_t container, std::uint32_t task,
                 const char* name, const GomTaskTimingConfig& timing);
    [[nodiscard]] std::size_t RegisteredTasks() const noexcept { return tasks_.size(); }
    // Actual typed container state for owner composition/preflight checks.
    GomTaskContainerState& ContainerStateAt(std::uint32_t address) { return views_.ContainerAt(address); }

    std::uint32_t AllocateMemory(std::uint32_t bytes) override;
    std::uint32_t FreeMemory(std::uint32_t address) override;
    std::uint32_t ReadWord(std::uint32_t address) override;
    void WriteWord(std::uint32_t address, std::uint32_t value) override;
    void CopyCString(std::uint32_t destination, const char* source,
                     std::uint32_t bytes) override;
    void DeleteTask(std::uint32_t task, std::uint32_t flags) override;
    GomTaskBaseState& TaskAt(std::uint32_t address) override;
    bool IsWaitComplete(std::uint32_t task) override;
    void BeginRun(std::uint32_t task) override;
    void Tick(std::uint32_t task, float delta) override;
    bool IsDurationComplete(std::uint32_t task) override;
    void Finish(std::uint32_t task) override;

private:
    [[nodiscard]] std::shared_ptr<IScriptTaskLifecycle> Lifecycle(
        std::uint32_t task) const;
    IStringBufferStorageRuntime& memory_;
    IScriptTaskStateViews& views_;
    GomTaskBase base_;
    GomTaskContainer container_;
    std::unordered_map<std::uint32_t, std::shared_ptr<IScriptTaskLifecycle>> tasks_;
};

}  // namespace pal4
