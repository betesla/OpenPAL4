#include "core/scene/machine_active_object_runtime.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
MachineActiveObjectRuntime::MachineActiveObjectRuntime(MachineMoveServices& b,MachineActiveObjectServices s):base_(b),services_(std::move(s)){
 const auto& a=services_.spawn;if(!services_.find||!services_.remove||!services_.add||!services_.control||!a.allocate||!a.allocate_helper||!a.free||!a.notify_previous||!a.construct_helper||!a.add_helper||!a.set_helper_owner||!a.mark_processed)throw std::invalid_argument("Machine active object services incomplete");
}
std::uint8_t MachineActiveObjectRuntime::SpawnFollowup(std::uint32_t task){
 helper_pending_=ReadWord(task+0x58)!=0 && ReadWord(task+0x40)!=0 && ReadWord(task+0x30)==0;
 try{const auto result=pal4::ActiveObjectTask::SpawnFollowup(task,*this);helper_pending_=false;return result;}catch(...){helper_pending_=false;throw;}
}
void MachineActiveObjectRuntime::BaseConstruct(std::uint32_t p){base_.BaseConstruct(p);}std::uint32_t MachineActiveObjectRuntime::BaseDestruct(std::uint32_t p){base_.BaseDestruct(p);return p;}
std::uint8_t MachineActiveObjectRuntime::TransientInitialByte(){return 0;}std::uint8_t MachineActiveObjectRuntime::ReadByte(std::uint32_t p){return base_.ReadByte(p);}std::uint32_t MachineActiveObjectRuntime::ReadWord(std::uint32_t p){return base_.ReadWord(p);}
void MachineActiveObjectRuntime::WriteByte(std::uint32_t p,std::uint8_t v){base_.WriteByte(p,v);}void MachineActiveObjectRuntime::WriteWord(std::uint32_t p,std::uint32_t v){base_.WriteWord(p,v);}void MachineActiveObjectRuntime::FreeMemory(std::uint32_t p){services_.spawn.free(p);}
std::uint32_t MachineActiveObjectRuntime::EmptyStringAddress(){return 0;}std::uint32_t MachineActiveObjectRuntime::GameObjectManager(){return 1;}std::uint32_t MachineActiveObjectRuntime::FindObjectByName(std::uint32_t m,std::uint32_t p){if(m!=1)throw std::logic_error("foreign object manager");std::string name;for(unsigned i=0;p&&i<CStringLength(p);++i)name.push_back(char(ReadByte(p+i)));return services_.find(name);}
std::uint32_t MachineActiveObjectRuntime::ArenaManager(){return 2;}void MachineActiveObjectRuntime::RemoveAnimatedObject(std::uint32_t a,std::uint32_t p){if(a!=2)throw std::logic_error("foreign arena");services_.remove(p);}void MachineActiveObjectRuntime::InvokeObjectControl(std::uint32_t p,std::uint32_t v){services_.control(p,v);}void MachineActiveObjectRuntime::AddAnimatedObject(std::uint32_t a,std::uint32_t p){if(a!=2)throw std::logic_error("foreign arena");services_.add(p);}
std::uint32_t MachineActiveObjectRuntime::CStringLength(std::uint32_t p){return base_.CStringLength(p);}void MachineActiveObjectRuntime::ThrowLength(){base_.ThrowLength();}void MachineActiveObjectRuntime::SetErrorFlag(std::uint32_t p,std::uint8_t v){(void)base_.SetErrorFlag(p,v);}void MachineActiveObjectRuntime::ReallocateText(std::uint32_t p,std::uint32_t n){base_.ReallocateText(p,n);}void MachineActiveObjectRuntime::CopyBytes(std::uint32_t d,std::uint32_t s,std::uint32_t n){base_.CopyBytes(d,s,n);}
std::uint32_t MachineActiveObjectRuntime::AllocateMemory(std::uint32_t n){if(helper_pending_){helper_pending_=false;if(n!=0x40)throw std::logic_error("active task helper size");return services_.spawn.allocate_helper(n);}return services_.spawn.allocate(n);}
std::uint32_t MachineActiveObjectRuntime::ConstructHelperTask(std::uint32_t p){return services_.spawn.construct_helper(p);}void MachineActiveObjectRuntime::AddHelperTask(std::uint32_t c,std::uint32_t p,std::uint32_t a,std::uint32_t b,std::uint32_t d){services_.spawn.add_helper(c,p,a,b,d);}void MachineActiveObjectRuntime::SetHelperOwner(std::uint32_t p,std::uint32_t o){services_.spawn.set_helper_owner(p,o);}
void MachineActiveObjectRuntime::NotifyPreviousTask(std::uint32_t p){services_.spawn.notify_previous(p);}void MachineActiveObjectRuntime::MarkProcessed(std::uint32_t c){services_.spawn.mark_processed(c);}
}
