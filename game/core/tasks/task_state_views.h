#pragma once
#include "core/scripting/script_object_task_runtime.h"
#include <map>
namespace pal4::portable {
class ObjectMemory;
// Borrows stable typed states whose actual representation is mapped in the same
// ObjectMemory. Rejects equal-valued mirrors and stale/unmapped backing images.
// The creating owner unbinds before releasing its image or task/container.
class TaskStateViews final:public IScriptTaskStateViews {
public:
    explicit TaskStateViews(ObjectMemory& memory):memory_(memory){}
    void BindContainer(std::uint32_t,GomTaskContainerState&);
    void BindTask(std::uint32_t,GomTaskBaseState&);
    void UnbindContainer(std::uint32_t);
    void UnbindTask(std::uint32_t);
    GomTaskContainerState& ContainerAt(std::uint32_t)override;
    GomTaskBaseState& TaskStateAt(std::uint32_t)override;
private:
    ObjectMemory& memory_;
    std::map<std::uint32_t,GomTaskContainerState*> containers_;
    std::map<std::uint32_t,GomTaskBaseState*> tasks_;
};
}
