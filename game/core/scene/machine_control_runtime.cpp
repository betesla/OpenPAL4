#include "core/scene/machine_control_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
struct MachineControlRuntime::Impl {
    ObjectMemory& memory;TaskStateViews& views;pal4::GomTaskBase base;MachineControlServices callbacks;
    Impl(ObjectMemory& m,TaskStateViews& v,pal4::ScriptObjectTaskRuntime& t,MachineControlServices c):memory(m),views(v),base(t),callbacks(std::move(c)){
        if(!callbacks.reset_actor_and_sync||!callbacks.process_ui_events||!callbacks.set_player_state||!callbacks.current_actor||!callbacks.set_actor_state)throw std::invalid_argument("Machine control services incomplete");
    }
};
MachineControlRuntime::MachineControlRuntime(ObjectMemory& m,TaskStateViews& v,pal4::ScriptObjectTaskRuntime& t,MachineControlServices c):impl_(std::make_unique<Impl>(m,v,t,std::move(c))){}
MachineControlRuntime::~MachineControlRuntime()=default;
void MachineControlRuntime::BaseConstruct(std::uint32_t p){(void)impl_->base.Construct(impl_->views.TaskStateAt(p));}
std::uint32_t MachineControlRuntime::ReadWord(std::uint32_t p){return impl_->memory.ReadDword(p);}
void MachineControlRuntime::WriteWord(std::uint32_t p,std::uint32_t v){impl_->memory.WriteDword(p,v);}
void MachineControlRuntime::WriteByte(std::uint32_t p,std::uint8_t v){impl_->memory.WriteByte(p,v);}
void MachineControlRuntime::ResetActorAndSync(std::uint32_t mode){impl_->callbacks.reset_actor_and_sync(mode);}
void MachineControlRuntime::ProcessUiEvents(std::uint32_t mode){impl_->callbacks.process_ui_events(mode);}
std::uint32_t MachineControlRuntime::CurrentActor(){return impl_->callbacks.current_actor();}
void MachineControlRuntime::SetActorState(std::uint32_t actor,std::string_view state){impl_->callbacks.set_actor_state(actor,state);}
void MachineControlRuntime::SetPlayerState(std::uint32_t value){impl_->callbacks.set_player_state(value);}
}
