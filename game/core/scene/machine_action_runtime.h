#pragma once

#include "core/tasks/action_task_object.h"
#include <functional>
#include <memory>

namespace pal4 { class ScriptObjectTaskRuntime; }
namespace pal4::portable {
class ActorPlayback;
class ObjectMemory;
class TaskStateViews;

// Borrows the creating Machine's actual playback and typed task storage.
// It advances no clock and owns no rendering objects or UI.
class MachineActionRuntime final : public IActionTaskRuntime {
public:
    MachineActionRuntime(ObjectMemory&, TaskStateViews&, ScriptObjectTaskRuntime&,
                         std::uint32_t owner, ActorPlayback*,
                         std::function<void(std::string_view)> play_sound);
    ~MachineActionRuntime();
    MachineActionRuntime(const MachineActionRuntime&) = delete;
    MachineActionRuntime& operator=(const MachineActionRuntime&) = delete;

    void BaseConstruct(std::uint32_t) override;
    std::uint32_t BaseDestruct(std::uint32_t) override;
    std::uint32_t ReadWord(std::uint32_t) override;
    std::uint8_t ReadByte(std::uint32_t) override;
    void WriteWord(std::uint32_t, std::uint32_t) override;
    void WriteByte(std::uint32_t, std::uint8_t) override;
    void InitializeEmptyString(std::uint32_t) override;
    void InitializeStringFromCString(std::uint32_t, std::uint32_t) override;
    void CleanupString(std::uint32_t) override;
    std::string CurrentAnimationName(std::uint32_t) override;
    std::int32_t CompareCaseInsensitive(std::uint32_t, std::string_view) override;
    void SetAnimation(std::uint32_t, std::uint32_t) override;
    std::uint32_t ClearAnimationFlag(std::uint32_t, std::uint32_t) override;
    void SetAnimationFlag(std::uint32_t, std::uint32_t) override;
    bool AnimationFlag(std::uint32_t) override;
    float AnimationLength(std::uint32_t) override;
    void SetAnimationTime(std::uint32_t, float) override;
    std::string ReadStringRecord(std::uint32_t) override;
    bool AppendSoundSuffix(std::string&, std::string_view) override;
    void PlayMusic(std::string_view, std::uint32_t) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
