#pragma once
#include "core/tasks/lock_control_task.h"
#include <functional>
#include <memory>
#include <string_view>
namespace pal4 {class ScriptObjectTaskRuntime;}
namespace pal4::portable {
class ObjectMemory;class TaskStateViews;
struct MachineControlServices {
    std::function<void(std::uint32_t)> reset_actor_and_sync,process_ui_events,set_player_state;
    std::function<std::uint32_t()> current_actor;
    std::function<void(std::uint32_t,std::string_view)> set_actor_state;
};
// Task image and GOM state remain owned by MachineTaskOwner.
class MachineControlRuntime final:public pal4::ILockControlTaskRuntime {
public:
    MachineControlRuntime(ObjectMemory&,TaskStateViews&,pal4::ScriptObjectTaskRuntime&,MachineControlServices);
    ~MachineControlRuntime() override;
    void BaseConstruct(std::uint32_t)override;
    std::uint32_t ReadWord(std::uint32_t)override;
    void WriteWord(std::uint32_t,std::uint32_t)override;
    void WriteByte(std::uint32_t,std::uint8_t)override;
    void ResetActorAndSync(std::uint32_t)override;
    void ProcessUiEvents(std::uint32_t)override;
    std::uint32_t CurrentActor()override;
    void SetActorState(std::uint32_t,std::string_view)override;
    void SetPlayerState(std::uint32_t)override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
