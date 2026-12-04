#pragma once
#include <memory>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class CombatPreparePlaybackServices;
// Handles the original combat_over type-one effect using its live word payload.
class CombatManagerOverEvents final {
public:
    CombatManagerOverEvents(ChapterCombatSystemOwner&,CombatActorManagerIdentity&,
        CombatPreparePlaybackServices&,pal4::NativeScriptEventRouter&);
    ~CombatManagerOverEvents();
    CombatManagerOverEvents(const CombatManagerOverEvents&)=delete;
    CombatManagerOverEvents& operator=(const CombatManagerOverEvents&)=delete;
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
