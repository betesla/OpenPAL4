#pragma once
#include "core/objects/active_object_task.h"
#include "core/scene/machine_move_runtime.h"
#include <functional>
namespace pal4::portable {
struct MachineActiveObjectServices {
    std::function<std::uint32_t(std::string_view)> find;
    std::function<void(std::uint32_t)> remove,add;
    std::function<void(std::uint32_t,std::uint32_t)> control;
    MachineMoveSpawnCallbacks spawn;
};
// Shared ActiveObjectTask uses borrowed typed task storage and actual scene callbacks.
class MachineActiveObjectRuntime final:public pal4::IActiveObjectTaskSpawnRuntime {
public:
    MachineActiveObjectRuntime(MachineMoveServices&,MachineActiveObjectServices);
    std::uint8_t SpawnFollowup(std::uint32_t task);
    void BaseConstruct(std::uint32_t)override;std::uint32_t BaseDestruct(std::uint32_t)override;
    std::uint8_t TransientInitialByte()override;std::uint8_t ReadByte(std::uint32_t)override;std::uint32_t ReadWord(std::uint32_t)override;
    void WriteByte(std::uint32_t,std::uint8_t)override;void WriteWord(std::uint32_t,std::uint32_t)override;void FreeMemory(std::uint32_t)override;
    std::uint32_t EmptyStringAddress()override;std::uint32_t GameObjectManager()override;std::uint32_t FindObjectByName(std::uint32_t,std::uint32_t)override;
    std::uint32_t ArenaManager()override;void RemoveAnimatedObject(std::uint32_t,std::uint32_t)override;void InvokeObjectControl(std::uint32_t,std::uint32_t)override;void AddAnimatedObject(std::uint32_t,std::uint32_t)override;
    std::uint32_t CStringLength(std::uint32_t)override;[[noreturn]] void ThrowLength()override;void SetErrorFlag(std::uint32_t,std::uint8_t)override;void ReallocateText(std::uint32_t,std::uint32_t)override;void CopyBytes(std::uint32_t,std::uint32_t,std::uint32_t)override;
    std::uint32_t AllocateMemory(std::uint32_t)override;std::uint32_t ConstructHelperTask(std::uint32_t)override;void AddHelperTask(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override;
    void SetHelperOwner(std::uint32_t,std::uint32_t)override;void NotifyPreviousTask(std::uint32_t)override;void MarkProcessed(std::uint32_t)override;
private:MachineMoveServices& base_;MachineActiveObjectServices services_;bool helper_pending_{};
};
}
