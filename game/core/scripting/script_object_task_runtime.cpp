#include "core/scripting/script_object_task_runtime.h"

#include <cstdint>
#include <stdexcept>
#include <utility>

namespace pal4 {

void ScriptObjectTaskRuntime::InitializeTaskContainer(
    const std::uint32_t address) {
    (void)container_.Initialize(views_.ContainerAt(address), 0u);
}

std::uint32_t ScriptObjectTaskRuntime::DestroyTaskContainer(
    const std::uint32_t address) {
    return container_.Destroy(views_.ContainerAt(address));
}

std::uint32_t ScriptObjectTaskRuntime::ClearTaskContainer(
    const std::uint32_t address) {
    return container_.CleanupObjects(views_.ContainerAt(address));
}

std::uint32_t ScriptObjectTaskRuntime::UpdateTaskContainer(
    std::uint32_t address, float elapsed) {
    return container_.Update(views_.ContainerAt(address), elapsed);
}

std::uint32_t ScriptObjectTaskRuntime::BeginWaiting(std::uint32_t address) {
    return container_.BeginWaiting(views_.ContainerAt(address));
}

void ScriptObjectTaskRuntime::RegisterTask(
    std::uint32_t task, std::shared_ptr<IScriptTaskLifecycle> lifecycle) {
    if (!task || !lifecycle || !tasks_.emplace(task, std::move(lifecycle)).second)
        throw std::invalid_argument("script task registration");
}

std::shared_ptr<IScriptTaskLifecycle> ScriptObjectTaskRuntime::Lifecycle(
    std::uint32_t task) const {
    const auto found = tasks_.find(task);
    if (found == tasks_.end())
        throw std::logic_error("script task lifecycle is not bound");
    return found->second;
}

void ScriptObjectTaskRuntime::AddTask(std::uint32_t container,
    std::uint32_t task, const char* name, const GomTaskTimingConfig& timing) {
    if (!container || !name)
        throw std::invalid_argument("script task append");
    (void)container_.AddTaskAndInitialize(views_.ContainerAt(container),
        container, TaskAt(task), task, name, timing);
}

std::uint32_t ScriptObjectTaskRuntime::AllocateMemory(
    const std::uint32_t bytes) {
    return memory_.Allocate(bytes);
}

std::uint32_t ScriptObjectTaskRuntime::FreeMemory(
    const std::uint32_t address) {
    return memory_.Free(address);
}

std::uint32_t ScriptObjectTaskRuntime::ReadWord(
    const std::uint32_t address) {
    return memory_.ReadDword(address);
}

void ScriptObjectTaskRuntime::WriteWord(
    const std::uint32_t address, const std::uint32_t value) {
    memory_.WriteDword(address, value);
}

void ScriptObjectTaskRuntime::CopyCString(
    const std::uint32_t destination, const char* source,
    const std::uint32_t bytes) {
    if (bytes == 0u) return;
    for(std::uint32_t i=0;i<bytes;++i)memory_.WriteByte(destination+i,static_cast<std::uint8_t>(source[i]));
}

void ScriptObjectTaskRuntime::DeleteTask(std::uint32_t task, std::uint32_t flags) {
    auto lifecycle = Lifecycle(task);
    lifecycle->Delete(task, flags);
    tasks_.erase(task);
}

GomTaskBaseState& ScriptObjectTaskRuntime::TaskAt(
    const std::uint32_t address) {
    (void)Lifecycle(address);
    return views_.TaskStateAt(address);
}

bool ScriptObjectTaskRuntime::IsWaitComplete(const std::uint32_t task) {
    if(const auto custom=Lifecycle(task)->IsWaitComplete(task))return *custom;
    return base_.IsWaitComplete(TaskAt(task));
}

void ScriptObjectTaskRuntime::BeginRun(std::uint32_t task) {
    Lifecycle(task)->Begin(task);
}

void ScriptObjectTaskRuntime::Tick(std::uint32_t task, float elapsed) {
    Lifecycle(task)->Tick(task, elapsed);
}

bool ScriptObjectTaskRuntime::IsDurationComplete(const std::uint32_t task) {
    return Lifecycle(task)->IsDurationComplete(task);
}

void ScriptObjectTaskRuntime::Finish(std::uint32_t task) {
    Lifecycle(task)->Finish(task);
}

}  // namespace pal4
