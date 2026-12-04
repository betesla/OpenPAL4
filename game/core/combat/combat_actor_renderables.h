#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>

namespace pal4 { class IAnimationEventQueueActivityRuntime; }
namespace pal4::portable {
class CombatActorRegistry;
class CombatRoster;
class ObjectMemory;

// Owns the 68-byte activity queue for each actor in the current first rosters.
// Synchronize immediately after each roster insertion, before actor startup.
// Activity records live in the same ObjectMemory and are handled by the real
// borrowed activity runtime, which must outlive this owner.
class CombatActorRenderables final {
public:
    CombatActorRenderables(ObjectMemory&,CombatActorRegistry&,const CombatRoster&,
                           IAnimationEventQueueActivityRuntime&);
    ~CombatActorRenderables();
    CombatActorRenderables(const CombatActorRenderables&)=delete;
    CombatActorRenderables& operator=(const CombatActorRenderables&)=delete;
    void SynchronizeRoster();
    void Add(std::uint32_t actor,std::uint32_t activity,bool owned,bool delayed=false);
    void Update(float elapsed);
    void UpdatePlayers(float elapsed);
    void UpdateMonsters(float elapsed);
    void Render(std::uint32_t context);
    [[nodiscard]] std::size_t Count(std::uint32_t actor) const;
    void Close();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
