#pragma once
#include "core/scripting/script_stack.h"
#include <memory>
namespace pal4::portable {
class SceneNpcs;
struct NpcBlendCompletion { ScriptToken token; std::string error; };
class NpcBlends {
public:
    explicit NpcBlends(SceneNpcs&);
    ~NpcBlends();
    NpcBlends(const NpcBlends&)=delete;
    NpcBlends& operator=(const NpcBlends&)=delete;
    ScriptResponse Start(ScriptToken,std::string_view,float duration,bool wait);
    std::vector<NpcBlendCompletion> Advance(float elapsed);
    void Clear();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
