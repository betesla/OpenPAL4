#pragma once
#include "core/scripting/script_object_task_runtime.h"
namespace pal4 {
// Existing native clients keep their interface; scheduling lives in the shared
// core. Only native typed views and direct string copying remain Win32-specific.
using INativeScriptTaskLifecycle=IScriptTaskLifecycle;
class NativeScriptObjectRuntime final:public ScriptObjectTaskRuntime {
public:
    explicit NativeScriptObjectRuntime(IStringBufferStorageRuntime&);
    void CopyCString(std::uint32_t,const char*,std::uint32_t)override;
};
}
