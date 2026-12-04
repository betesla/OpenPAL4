#pragma once
#include "core/scripting/script_stack.h"

namespace pal4::portable {
// Borrows the game stack and its real service chain. All methods run outside Tick.
class MonsterSceneScripts {
public:
    MonsterSceneScripts(ScriptStack& stack,IScriptContextServices& services,
        ScriptStack::CancelExternalWait cancel_external={});
    static std::string ModulePath(std::string_view world,std::string_view scene);
    // bytes must be the original current-world CSB; false means cached or missing entry.
    bool Push(std::string_view world,std::string_view scene,std::string_view function,
        std::span<const std::uint8_t> bytes,
        std::function<std::string(std::string_view)> decoder={});
    // Call at the normal frame-retirement boundary, before retiring other frames.
    bool RetireFinished();
private:
    struct Entry {std::uint64_t id;std::string module;};
    ScriptStack& stack_;
    IScriptContextServices& services_;
    ScriptStack::CancelExternalWait cancel_external_;
    std::vector<Entry> entries_;
};
}
