#include "core/scene/machine_script_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <array>
#include <span>
#include <stdexcept>
#include <utility>

using namespace pal4;
using namespace pal4::portable;

namespace {
struct Image {
    GomTaskBaseState base;
    std::array<std::uint32_t,8> tail{};
};
static_assert(sizeof(Image)==0x5c);
void Check(bool value) {
    if(!value) throw std::logic_error("Machine Script runtime mismatch");
}
}

int main() {
    ObjectMemory memory;
    TaskStateViews views(memory);
    ScriptObjectTaskRuntime tasks(memory,views);
    const auto owner=memory.Allocate(0x300);
    const auto text=memory.Allocate(9);
    constexpr char name[]="func7002";
    for(std::uint32_t i=0;i<sizeof(name);++i) memory.WriteByte(text+i,name[i]);
    MachineMoveServices base(memory,views,tasks,owner,[](auto,const auto&){});
    unsigned pushes=0;
    bool active=false,busy=true,accept=true;
    unsigned reversed=0;
    MachineScriptServices services;
    services.actor_control_active=[] { return false; };
    services.script_system_busy=[&] { return busy; };
    services.script_path_active=[&] { return active; };
    services.contains=[&](auto entry) { Check(entry==name);return active; };
    services.push=[&](auto entry) { Check(entry==name);++pushes;active=accept;return accept; };
    services.spawn.allocate=[&](auto n) { return memory.Allocate(n); };
    services.spawn.allocate_helper=[](auto) -> std::uint32_t { throw std::logic_error("unexpected helper"); };
    services.spawn.free=[&](auto p) { (void)memory.Free(p); };
    services.spawn.construct_helper=[](auto) -> std::uint32_t { throw std::logic_error("unexpected helper"); };
    services.spawn.add_helper=[](auto,auto,auto,auto,auto) { throw std::logic_error("unexpected helper"); };
    services.spawn.set_helper_owner=[](auto,auto) { throw std::logic_error("unexpected helper"); };
    services.spawn.notify_previous=[&](auto p) { Check(p==17);++reversed; };
    services.spawn.mark_processed=[](auto) { throw std::logic_error("unexpected helper"); };
    MachineScriptRuntime runtime(base,std::move(services));
    Image image{};
    const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image,1)));
    views.BindTask(p,image.base);
    runtime.Construct(p);
    runtime.Initialize(p,owner,text,1,42);
    Check(!runtime.Enter(p) && memory.ReadByte(p+0x3c)==1 && pushes==0);

    busy=false;
    runtime.Initialize(p,owner,text,1,42);
    accept=false;
    bool failed=false;
    try { (void)runtime.Enter(p); } catch(const std::runtime_error&) { failed=true; }
    Check(failed);
    accept=true;
    Check(runtime.Enter(p) && pushes==2 && !memory.ReadByte(p+0x3c));
    Check(runtime.Update(p) && !memory.ReadByte(p+0x3c));
    active=false;
    Check(runtime.Update(p) && memory.ReadByte(p+0x3c)==1);
    runtime.Initialize(p,owner,text,0,42);
    Check(runtime.Enter(p) && pushes==3 && active && memory.ReadByte(p+0x3c)==1);

    memory.WriteDword(p+0x30,17);
    Check(runtime.SpawnFollowup(p) && reversed==1);
    memory.WriteDword(p+0x30,0);
    runtime.Destruct(p);
    views.UnbindTask(p);
    memory.UnmapBorrowed(p);
    memory.Free(text);
    memory.Free(owner);
    Check(memory.OwnedAllocationCount()==0);
}
