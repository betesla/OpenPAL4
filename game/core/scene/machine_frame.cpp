#include "core/scene/machine_frame.h"
#include "core/objects/object_memory.h"
#include "core/scripting/script_object_task_runtime.h"
#include "core/scene/gob_machine.h"
#include <cmath>
#include <span>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
namespace {void Require(bool value,const char* text){if(!value)throw std::logic_error(text);}}
struct MachineFrame::Impl final:IGobMachineFrameRuntime {
    ObjectMemory& memory;std::uint32_t object;ScriptObjectTaskRuntime& tasks;MachineFrameServices services;
    bool busy{},failed{};
    Impl(ObjectMemory& m,std::uint32_t id,ScriptObjectTaskRuntime& t,MachineFrameServices s):memory(m),object(id),tasks(t),services(std::move(s)){
        Require(object&&services.base_frame&&services.animation&&services.trigger&&services.readd_active&&services.refresh_minimap,"incomplete Machine frame services");Validate();
    }
    void Validate(){
        for(const auto offset:{0x190u,0x198u,0x278u,0x27cu,0x280u,0x2a4u,0x2a8u})(void)memory.ReadDword(object+offset);
        for(const auto offset:{GobMachine::kPrimaryTasksOffset,GobMachine::kContextTasksOffset}){
            const auto id=object+offset;auto& state=tasks.ContainerStateAt(id);
            Require(memory.IsBorrowedRepresentation(id,std::as_bytes(std::span(&state,1))),"Machine frame container is not its actual mapped state");
            Require(state.sentinel&&memory.ReadDword(state.sentinel)&&memory.ReadDword(state.sentinel+4),"Machine frame container is not constructed");
        }
    }
    std::uint32_t ReadWord(std::uint32_t id)override{return memory.ReadDword(id);}
    void WriteWord(std::uint32_t id,std::uint32_t value)override{memory.WriteDword(id,value);}
    std::uint8_t ReadByte(std::uint32_t id)override{return memory.ReadByte(id);}
    void UpdateBaseClump(float seconds)override{services.base_frame(seconds);}
    void UpdateAnimation(std::uint32_t id,float seconds)override{Require(id==object+GobMachine::kStateOffset,"foreign Machine animation");services.animation(seconds);}
    std::uint32_t UpdateTaskContainer(std::uint32_t id,float seconds)override{
        Require(id==object+GobMachine::kPrimaryTasksOffset||id==object+GobMachine::kContextTasksOffset,"foreign Machine task container");return tasks.UpdateTaskContainer(id,seconds);
    }
    std::uint32_t TriggerTaskRun(std::uint32_t id,const std::array<float,3>& value)override{Require(id==object&&value==std::array<float,3>{},"foreign Machine trigger");return services.trigger();}
    void ReaddActiveSceneObject(std::uint32_t id,float weight)override{Require(id==object&&weight==1.f,"foreign Machine active registration");services.readd_active();}
    std::uint32_t RefreshMinimap()override{return services.refresh_minimap();}
};
MachineFrame::MachineFrame(ObjectMemory& m,std::uint32_t id,ScriptObjectTaskRuntime& tasks,MachineFrameServices s):impl_(std::make_unique<Impl>(m,id,tasks,std::move(s))){}
MachineFrame::~MachineFrame()=default;
std::uint32_t MachineFrame::Advance(float seconds){
    auto& s=*impl_;Require(!s.busy&&!s.failed,"Machine frame is reentrant or failed");Require(std::isfinite(seconds)&&seconds>=0,"invalid Machine frame time");s.Validate();s.busy=true;
    struct Guard{bool& value;~Guard(){value=false;}} guard{s.busy};
    try{return GobMachine::UpdateRuntimeAndTasks(s.object,seconds,s);}catch(...){s.failed=true;throw;}
}
bool MachineFrame::Failed()const{return impl_->failed;}
}
