#include "core/scene/machine_quake_runtime.h"
#include <bit>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
MachineQuakeRuntime::MachineQuakeRuntime(MachineMoveServices& b,MachineQuakeServices s):base_(b),services_(std::move(s)){if(!services_.initialize||!services_.active)throw std::invalid_argument("Machine quake camera services missing");}
void MachineQuakeRuntime::BaseConstruct(std::uint32_t p){base_.BaseConstruct(p);}std::uint32_t MachineQuakeRuntime::BaseDestruct(std::uint32_t p){base_.BaseDestruct(p);return p;}
std::uint32_t MachineQuakeRuntime::ReadWord(std::uint32_t p){return base_.ReadWord(p);}void MachineQuakeRuntime::WriteWord(std::uint32_t p,std::uint32_t v){base_.WriteWord(p,v);}void MachineQuakeRuntime::WriteByte(std::uint32_t p,std::uint8_t v){base_.WriteByte(p,v);}std::uint8_t MachineQuakeRuntime::ReadByte(std::uint32_t p){return base_.ReadByte(p);}std::uint8_t MachineQuakeRuntime::TransientInitialByte(){return 0;}void MachineQuakeRuntime::FreeMemory(std::uint32_t p){base_.FreeMemory(p);}
std::uint32_t MachineQuakeRuntime::GetCameraSubsystem(){return 1;}std::uint32_t MachineQuakeRuntime::GetActiveCameraInternalId(std::uint32_t p){if(p!=1)throw std::logic_error("foreign quake subsystem");return 2;}
void MachineQuakeRuntime::InitializeCameraParameters(std::uint32_t p,std::uint32_t t,std::uint32_t a,std::uint32_t f){if(p!=2)throw std::logic_error("foreign quake camera");services_.initialize(std::bit_cast<float>(t),std::bit_cast<float>(a),std::bit_cast<float>(f));}
void MachineQuakeRuntime::SetCameraActive(std::uint32_t p,std::uint32_t v){if(p!=2||v>1)throw std::logic_error("foreign quake activation");services_.active(v!=0);}
}
