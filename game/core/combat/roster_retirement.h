#pragma once
#include <cstdint>
#include <functional>
#include <memory>

namespace pal4 { class IActorManagerEffectCleanupRuntime; }
namespace pal4::portable {
class CombatStartOwner;
class CombatActorEffectOwner;
class CombatActorStartFactory;

// Borrows each actor's actual effect image and cleanup runtime. The resolver
// must return a live image for every roster actor, including reserve Players.
struct CombatRetirementEffectOwner {
    std::uint32_t image{};
    pal4::IActorManagerEffectCleanupRuntime* runtime{};
};
class ChapterCombatRosterRetirement final {
public:
    using Resolve = std::function<CombatRetirementEffectOwner(std::uint32_t)>;
    ChapterCombatRosterRetirement(CombatStartOwner&,Resolve);
    ChapterCombatRosterRetirement(CombatStartOwner&,Resolve,CombatActorEffectOwner&);
    ChapterCombatRosterRetirement(CombatStartOwner&,CombatActorStartFactory&,CombatActorEffectOwner&);
    ~ChapterCombatRosterRetirement();
    ChapterCombatRosterRetirement(const ChapterCombatRosterRetirement&)=delete;
    ChapterCombatRosterRetirement& operator=(const ChapterCombatRosterRetirement&)=delete;
    // The queue and other actor borrowers must already be retired. Invokes
    // 52DE40 for Players then Monsters, then retires the drained Start graph.
    void Run();
    // Original actor388 during death; Run skips actors already released here.
    void ReleaseActor(std::uint32_t actor);
    // Original actor388 from skill 9126; does not remove the roster identity.
    void ReleaseConditionalActor(std::uint32_t actor);
private:
    void SetEffectRetirement(std::function<void()>);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
