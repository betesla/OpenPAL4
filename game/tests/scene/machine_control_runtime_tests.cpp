#include "core/scene/machine_control_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <array>
#include <span>
#include <stdexcept>
#include <string>
using namespace pal4;using namespace pal4::portable;
struct Image{GomTaskBaseState base;std::array<std::uint32_t,2> tail{};};
int main(){
 ObjectMemory memory;TaskStateViews views(memory);ScriptObjectTaskRuntime tasks(memory,views);Image image{};
 auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image,1)));views.BindTask(p,image.base);
 std::string trace;MachineControlRuntime runtime(memory,views,tasks,{
  [&](auto v){trace+=v?'R':'r';},[&](auto v){trace+=v?'U':'u';},[&](auto v){trace+=v?'P':'p';},
  []{return 7u;},[&](auto actor,auto state){if(actor!=7||state!="C01")throw std::logic_error("actor reset");trace+='A';}});
 (void)LockControlTask::Construct(p,runtime);memory.WriteDword(p+0x40,1);if(!LockControlTask::Enter(p,runtime)||trace!="ruAp"||!memory.ReadByte(p+0x3c))throw std::logic_error("lock ordering");
 (void)UnlockControlTask::Construct(p,runtime);memory.WriteDword(p+0x40,1);if(!UnlockControlTask::Enter(p,runtime)||trace!="ruApRUP"||!memory.ReadByte(p+0x3c))throw std::logic_error("unlock ordering");
 memory.WriteDword(p+0x40,0);if(UnlockControlTask::Enter(p,runtime))throw std::logic_error("null owner triggered");
 views.UnbindTask(p);memory.UnmapBorrowed(p);
}
