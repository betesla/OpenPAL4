#include "core/tasks/task_state_views.h"
#include "core/objects/object_memory.h"
#include <span>
#include <bit>
#include <stdexcept>
#include <type_traits>
namespace pal4::portable {
static_assert(std::endian::native==std::endian::little,"PAL4 typed task images require little endian");
namespace {
template<class T>void Validate(ObjectMemory& memory,std::uint32_t address,T& state){
    static_assert(std::is_trivially_copyable_v<T>);
    if(!memory.IsBorrowedRepresentation(address,std::as_bytes(std::span(&state,1))))throw std::logic_error("task state is not its actual mapped typed image");
}
}
void TaskStateViews::BindContainer(std::uint32_t address,GomTaskContainerState& state){
    Validate(memory_,address,state);for(const auto& [id,p]:containers_){(void)id;if(p==&state)throw std::logic_error("container state already has a logical identity");}
    if(!containers_.emplace(address,&state).second)throw std::logic_error("container view already bound");
}
void TaskStateViews::BindTask(std::uint32_t address,GomTaskBaseState& state){
    Validate(memory_,address,state);for(const auto& [id,p]:tasks_){(void)id;if(p==&state)throw std::logic_error("task state already has a logical identity");}
    if(!tasks_.emplace(address,&state).second)throw std::logic_error("task view already bound");
}
void TaskStateViews::UnbindContainer(std::uint32_t address){if(!containers_.erase(address))throw std::logic_error("container view not bound");}
void TaskStateViews::UnbindTask(std::uint32_t address){if(!tasks_.erase(address))throw std::logic_error("task view not bound");}
GomTaskContainerState& TaskStateViews::ContainerAt(std::uint32_t address){auto& state=*containers_.at(address);Validate(memory_,address,state);return state;}
GomTaskBaseState& TaskStateViews::TaskStateAt(std::uint32_t address){auto& state=*tasks_.at(address);Validate(memory_,address,state);return state;}
}
