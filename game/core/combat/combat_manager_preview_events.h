#pragma once
#include <cstdint>
#include <memory>
namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ChapterCombatSystemOwner;
class ChapterCombatStatsActors;
class CombatActorRegistry;
class EffectPlayback;
class CombatActorManagerIdentity;
// Owns four actor-position preview subscriptions. All dependencies outlive it.
class CombatManagerPreviewEvents final {
public:
    CombatManagerPreviewEvents(ChapterCombatSystemOwner&,CombatActorRegistry&,
        ChapterCombatStatsActors&,EffectPlayback&,pal4::NativeScriptEventRouter&);
    CombatManagerPreviewEvents(ChapterCombatSystemOwner&,CombatActorRegistry&,
        ChapterCombatStatsActors&,CombatActorManagerIdentity&,pal4::NativeScriptEventRouter&);
    ~CombatManagerPreviewEvents();
    CombatManagerPreviewEvents(const CombatManagerPreviewEvents&)=delete;
    CombatManagerPreviewEvents& operator=(const CombatManagerPreviewEvents&)=delete;
    void Close();
private:
    void BindManagerIdentity(CombatActorManagerIdentity&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
