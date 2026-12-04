#pragma once
#include "core/scripting/script_stack.h"
#include <iosfwd>
#include <memory>
#include <span>
namespace pal4 {class ICombatConfigurationState;struct ScriptCommandRecord;}
namespace pal4::portable {
class IMonsterCombatHandoffServices;
// Process-owned script queue/configuration; the registered Combat owner is
// borrowed only while bound. This does not create a battle engine or result.
class ChapterCombatScripts final {
public:
    explicit ChapterCombatScripts(std::ostream&);
    ~ChapterCombatScripts();
    ChapterCombatScripts(const ChapterCombatScripts&)=delete;
    ChapterCombatScripts& operator=(const ChapterCombatScripts&)=delete;
    static bool Handles(int id) noexcept{return (id>=92&&id<=96)||id==218||id==230;}
    ScriptResponse Invoke(const ScriptRequest&);
    void BindHandoff(IMonsterCombatHandoffServices&);
    void UnbindHandoff();
    bool HandoffBound() const noexcept;
    pal4::ICombatConfigurationState& Configuration() noexcept;
    std::span<const pal4::ScriptCommandRecord> PendingMonsters() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
