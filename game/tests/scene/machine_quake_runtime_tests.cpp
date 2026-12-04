#include "core/scene/machine_quake_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <array>
#include <span>
#include <bit>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
struct Image{GomTaskBaseState base;std::array<std::uint32_t,5> tail{};};
int main(){ObjectMemory memory;TaskStateViews views(memory);ScriptObjectTaskRuntime tasks(memory,views);Image image{};const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image,1)));views.BindTask(p,image.base);const auto owner=memory.Allocate(0x300);
 MachineMoveServices base(memory,views,tasks,owner,[](auto,const auto&){});unsigned calls{};bool enabled{};
 MachineQuakeRuntime runtime(base,{[&](float t,float a,float f){if(t!=3||a!=2||f!=4)throw std::logic_error("quake parameters");++calls;},[&](bool value){enabled=value;++calls;}});
 (void)CameraQuakeTask::Construct(p,runtime);(void)CameraQuakeTask::Initialize(p,owner,std::bit_cast<std::uint32_t>(3.f),std::bit_cast<std::uint32_t>(2.f),std::bit_cast<std::uint32_t>(4.f),0,runtime);
 if(!CameraQuakeTask::Enter(p,runtime)||!enabled||calls!=2||!CameraQuakeTask::ValidateOwner(p,runtime))throw std::logic_error("quake start");
 (void)CameraQuakeTask::Destruct(p,runtime);(void)CameraQuakeTerminateTask::Construct(p,runtime);(void)GomTaskOwnerContext::InitializePlain(p,owner,0,runtime);
 if(!CameraQuakeTerminateTask::Enter(runtime)||enabled||calls!=3||!CameraQuakeTerminateTask::ValidateOwner(p,runtime))throw std::logic_error("quake stop");
 (void)CameraQuakeTerminateTask::Destruct(p,runtime);views.UnbindTask(p);memory.UnmapBorrowed(p);memory.Free(owner);}
