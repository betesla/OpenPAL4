#include "core/scene/machine_active_object_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <array>
#include <span>
#include <stdexcept>
#include <string>
using namespace pal4;using namespace pal4::portable;
struct Image{GomTaskBaseState base;std::array<std::uint32_t,8> tail{};};
int main(){ObjectMemory memory;TaskStateViews views(memory);ScriptObjectTaskRuntime tasks(memory,views);Image image{};auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image,1)));views.BindTask(p,image.base);auto owner=memory.Allocate(0x300);auto text=memory.Allocate(7);const char name[]="flag01";for(unsigned i=0;i<sizeof(name);++i)memory.WriteByte(text+i,name[i]);
 MachineMoveServices base(memory,views,tasks,owner,[](auto,const auto&){});std::string trace;
 MachineActiveObjectServices service;service.find=[&](auto n){if(n!="flag01")throw std::logic_error("name");trace+='F';return 77u;};service.remove=[&](auto v){if(v!=77)throw std::logic_error("remove");trace+='R';};service.control=[&](auto v,auto c){if(v!=77||c!=1)throw std::logic_error("control");trace+='C';};service.add=[&](auto v){if(v!=77)throw std::logic_error("add");trace+='A';};
 auto& s=service.spawn;s.allocate=[&](auto n){return memory.Allocate(n);};s.allocate_helper=s.allocate;s.free=[&](auto x){if(x)memory.Free(x);};s.notify_previous=[](auto){};s.construct_helper=[](auto p){return p;};s.add_helper=[](auto,auto,auto,auto,auto){};s.set_helper_owner=[](auto,auto){};s.mark_processed=[](auto){};
 MachineActiveObjectRuntime runtime(base,std::move(service));(void)ActiveObjectTask::Construct(p,runtime);(void)ActiveObjectTask::Initialize(p,owner,text,1,0,runtime);
 if(!ActiveObjectTask::Enter(p,runtime)||trace!="FRCA"||!memory.ReadByte(p+0x3c))throw std::logic_error("active object order");
 (void)ActiveObjectTask::Destruct(p,runtime);views.UnbindTask(p);memory.UnmapBorrowed(p);memory.Free(text);memory.Free(owner);
}
