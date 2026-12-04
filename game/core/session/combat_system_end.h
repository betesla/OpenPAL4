#pragma once
#include <cstdint>
#include <functional>
#include <memory>

namespace pal4::portable {
class ChapterCombatSystemOwner;
class CombatTargetCommandOwner;
class CombatAttackActions;
class ChapterCombatRosterRetirement;
class CombatActorManagerIdentity;
class CombatActorEffectOwner;
class CombatStartInputCallbackProvider;
class ChapterCombatEndBorrowers;
class CombatManagerControlEvents;
class ICombatScreenCatalog;
}
namespace pal4 {class ICombatSystemStartRenderRuntime;}
namespace pal4::sdl_game {
class ChapterCombatConsoleQueue;

// Borrowed owners remain live until End returns and the enclosing frame has
// unwound. A fresh roster retirement owner is required for each battle.
class ChapterCombatSystemEnd final {
public:
    using RetireBorrowers=std::function<void()>;
    using CleanupGameObject=std::function<void(std::uint32_t)>;
    using RestoreRenderCallback=std::function<void(std::uint32_t)>;
    ChapterCombatSystemEnd(portable::ChapterCombatSystemOwner&,
        portable::CombatTargetCommandOwner&,portable::CombatAttackActions&,
        portable::ChapterCombatRosterRetirement&,ChapterCombatConsoleQueue&,
        RetireBorrowers,CleanupGameObject,RestoreRenderCallback);
    ChapterCombatSystemEnd(portable::ChapterCombatSystemOwner&,
        portable::CombatTargetCommandOwner&,portable::CombatAttackActions&,
        portable::ChapterCombatRosterRetirement&,ChapterCombatConsoleQueue&,
        portable::CombatActorManagerIdentity&,portable::CombatActorEffectOwner&,portable::CombatManagerControlEvents&,
        portable::ICombatScreenCatalog&,portable::CombatStartInputCallbackProvider&,
        pal4::ICombatSystemStartRenderRuntime&,portable::ChapterCombatEndBorrowers&);
    ~ChapterCombatSystemEnd();
    ChapterCombatSystemEnd(const ChapterCombatSystemEnd&)=delete;
    ChapterCombatSystemEnd& operator=(const ChapterCombatSystemEnd&)=delete;
    void Run(std::uint32_t system);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
