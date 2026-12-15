#pragma once

#include "core/scripting/script_stack.h"
#include <array>
#include <memory>
#include <vector>

namespace pal4::portable {
class SceneNpcs;

class NpcFlights final {
public:
    explicit NpcFlights(SceneNpcs&);
    ~NpcFlights();
    NpcFlights(const NpcFlights&)=delete;
    NpcFlights& operator=(const NpcFlights&)=delete;

    ScriptResponse Start(ScriptToken,std::string_view npc,std::array<float,3> target,bool wait);
    std::vector<ScriptToken> Advance(double elapsed);
    bool Cancel(ScriptToken);

    void RetireNpc(std::uint32_t handle);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
