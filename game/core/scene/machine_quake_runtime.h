#pragma once
#include "core/scene/camera_sequence_task.h"
#include "core/scene/machine_move_runtime.h"
#include <functional>
namespace pal4::portable {
struct MachineQuakeServices {std::function<void(float,float,float)> initialize;std::function<void(bool)> active;};
class MachineQuakeRuntime final:public ICameraQuakeRuntime {
public:
 MachineQuakeRuntime(MachineMoveServices&,MachineQuakeServices);
 void BaseConstruct(std::uint32_t)override;std::uint32_t BaseDestruct(std::uint32_t)override;
 std::uint32_t ReadWord(std::uint32_t)override;void WriteWord(std::uint32_t,std::uint32_t)override;void WriteByte(std::uint32_t,std::uint8_t)override;std::uint8_t ReadByte(std::uint32_t)override;std::uint8_t TransientInitialByte()override;void FreeMemory(std::uint32_t)override;
 std::uint32_t GetCameraSubsystem()override;std::uint32_t GetActiveCameraInternalId(std::uint32_t)override;
 void InitializeCameraParameters(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override;void SetCameraActive(std::uint32_t,std::uint32_t)override;
private:MachineMoveServices& base_;MachineQuakeServices services_;
};
}
