#pragma once
#include "core/characters/movement_task.h"
#include "core/characters/move_self_rotate_task.h"
#include "core/tasks/rotate_task.h"
#include <cstdint>
#include <array>
#include <functional>
#include <memory>
namespace pal4 {class ScriptObjectTaskRuntime;}
namespace pal4::portable {
class ObjectMemory;class TaskStateViews;
struct MachineMoveSpawnCallbacks {
    std::function<std::uint32_t(std::uint32_t)> allocate;
    std::function<std::uint32_t(std::uint32_t)> allocate_helper;
    std::function<void(std::uint32_t)> free;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> add_reverse;
    std::function<void(std::uint32_t,std::uint32_t)> insert_owner;
    std::function<void(std::uint32_t)> notify_previous;
    std::function<std::uint32_t(std::uint32_t)> construct_helper;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)> add_helper;
    std::function<void(std::uint32_t,std::uint32_t)> set_helper_owner;
    std::function<void(std::uint32_t)> mark_processed;
};
struct MachineMoveEffectServices {
    std::function<pal4::MoveTaskEffectHandle(std::string_view,std::array<float,3>,std::int32_t,bool)> create;
    std::function<bool(pal4::MoveTaskEffectHandle)> contains;
    std::function<void(pal4::MoveTaskEffectHandle&)> stop;
    std::function<void(pal4::MoveTaskEffectHandle,std::uint32_t)> visibility;
};
struct MachineMoveAudioServices {
    std::function<std::uint32_t(std::string_view,std::int32_t)> play;
    std::function<bool(std::uint32_t)> exists,playing;
    std::function<void(std::uint32_t)> stop,pause;
};
class MachineMoveServices final:public pal4::IRotateTaskSpawnRuntime,public pal4::IMovementTaskSpawnRuntime,public pal4::IMoveSelfRotateSpawnRuntime {
public:
    void BindSelfRotation(std::function<std::array<float,3>()>,std::function<std::array<float,3>(std::array<float,3>)>,std::function<void(pal4::MoveTaskEffectHandle)>);
    pal4::MoveTaskVector FrameForwardVector(std::uint32_t) override;
    pal4::MoveTaskVector UpdateFrameRotation(std::uint32_t,const pal4::MoveTaskVector&) override;
    void RotateOwner(std::uint32_t,const pal4::MoveTaskVector&,std::uint32_t) override;
    void SetEffectProperties(std::uint32_t,std::uint32_t) override;
    using SetPosition=std::function<void(std::uint32_t,const pal4::MoveTaskVector&)>;
    MachineMoveServices(ObjectMemory&,TaskStateViews&,pal4::ScriptObjectTaskRuntime&,std::uint32_t owner,SetPosition);
    ~MachineMoveServices() override;
    void BindSpawn(MachineMoveSpawnCallbacks);
    void BindEffects(MachineMoveEffectServices);
    void BindAudio(MachineMoveAudioServices);
    void BindRotation(SetPosition);
    bool AudioBound()const noexcept;
    void BindClumpFrame(std::function<std::uint32_t(std::uint32_t)>);
    std::uint32_t AllocateMemory(std::uint32_t) override;
    void AddReverseTask(std::uint32_t,std::uint32_t,std::uint32_t) override;
    void InsertOwnerTask(std::uint32_t,std::uint32_t) override;
    void NotifyPreviousTask(std::uint32_t) override;
    std::uint32_t ConstructHelperTask(std::uint32_t) override;
    void AddHelperTask(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override;
    void SetHelperOwner(std::uint32_t,std::uint32_t) override;
    void MarkProcessed(std::uint32_t) override;
    void BaseConstruct(std::uint32_t) override;void BaseDestruct(std::uint32_t) override;
    std::uint8_t TransientInitialByte() override;std::uint8_t ReadByte(std::uint32_t) override;std::uint32_t ReadWord(std::uint32_t) override;
    void WriteByte(std::uint32_t,std::uint8_t) override;void WriteWord(std::uint32_t,std::uint32_t) override;void FreeMemory(std::uint32_t) override;
    void ConstructNameNode(std::uint32_t) override;void ReleaseText(std::uint32_t) override;
    bool AudioIsActive(std::uint32_t) override;void AudioPlaySound(std::uint32_t) override;bool EffectNeedsUpdate(std::uint32_t) override;void EffectUpdate(std::uint32_t) override;void EffectReset(std::uint32_t) override;
    std::uint32_t BuildSoundPath(std::uint32_t,std::string_view) override;void ReleaseSoundPath(std::uint32_t) override;std::uint32_t EmptyStringAddress() override;std::uint32_t PlayMusic(std::uint32_t,std::uint32_t) override;
    pal4::MoveTaskEffectHandle CreateEffect(std::uint32_t,std::uint32_t,std::uint32_t,bool) override;void ReleaseTemporaryEffect(pal4::MoveTaskEffectHandle) override;void SetEffectVisibility(std::uint32_t,std::uint32_t) override;
    float InterpolateFloat(float,float,float,std::uint32_t) override;void SetOwnerPosition(std::uint32_t,const pal4::MoveTaskVector&,std::uint32_t) override;
    void SetOwnerRotation(std::uint32_t,const pal4::MoveTaskVector&,std::uint32_t) override;
    std::uint32_t CStringLength(std::uint32_t) override;[[noreturn]] void ThrowLength() override;std::uint32_t SetErrorFlag(std::uint32_t,std::uint8_t) override;void ReallocateText(std::uint32_t,std::uint32_t) override;void CopyBytes(std::uint32_t,std::uint32_t,std::uint32_t) override;
    std::uint8_t AudioIsPlaying(std::uint32_t) override;std::uint8_t AudioStopSound(std::uint32_t) override;std::uint8_t AudioPauseSound(std::uint32_t) override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
// A Move0 execution lease over a task image already constructed and initialized
// by the Machine/GOM owner. Runtime and task must outlive the lease.
class MachineMoveRuntime final {
public:
    MachineMoveRuntime(pal4::IMoveTaskRuntime&,std::uint32_t task,std::uint32_t owner);
    MachineMoveRuntime(const MachineMoveRuntime&)=delete;
    MachineMoveRuntime& operator=(const MachineMoveRuntime&)=delete;
    void Begin();
    void Tick(float seconds);
    [[nodiscard]] bool Complete() const;
private:
    pal4::IMoveTaskRuntime& runtime_;std::uint32_t task_,owner_;bool begun_{},failed_{};
};
}
