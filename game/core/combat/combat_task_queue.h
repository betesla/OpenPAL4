#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <functional>
#include <vector>
namespace pal4 { class INativeCombatTaskDomain; }
namespace pal4::portable {
class CombatActorRegistry; class CombatSkillSystemOwner;
struct CombatQueuedTaskObservation { std::uint32_t task{}, actor{}; bool ready{}, enabled{}; };
// Actual owned parent queue; the borrowed domain owns every registered task.
// Domain and registry must outlive the queue and all assigned children.
class CombatTaskQueue final {
public:
    // An empty queue may be constructed before its task domains exist.
    CombatTaskQueue(CombatActorRegistry&,CombatSkillSystemOwner&);
    CombatTaskQueue(CombatActorRegistry&,CombatSkillSystemOwner&,pal4::INativeCombatTaskDomain&);
    ~CombatTaskQueue();
    CombatTaskQueue(const CombatTaskQueue&)=delete;
    CombatTaskQueue& operator=(const CombatTaskQueue&)=delete;
    std::uint32_t Register(std::uint32_t task);
    void BindDomain(pal4::INativeCombatTaskDomain&);
    void UnbindDomain(pal4::INativeCombatTaskDomain&);
    // Original actor virtual 480 is EndAction; bind the actual actor owner.
    void BindIdentityAction(std::function<void(std::uint32_t)>);
    void UnbindIdentityAction();
    // The actor owns this second task independently of the scheduled task.
    void AssignActorChild(std::uint32_t actor,std::uint32_t task);
    [[nodiscard]] std::uint32_t ActorChild(std::uint32_t actor) const;
    void Update(float delta);
    // Original reset is also valid synchronously from an active task update.
    void ResetFlags();
    // Original Start queue cleanup; actor-owned children are independent.
    void CleanupQueued();
    void Clear();
    [[nodiscard]] std::size_t Count() const noexcept;
    [[nodiscard]] std::vector<CombatQueuedTaskObservation> Observe() const;
    [[nodiscard]] bool Contains(std::uint32_t task) const noexcept;
    [[nodiscard]] bool Uses(const CombatActorRegistry&,const CombatSkillSystemOwner&) const noexcept;
    [[nodiscard]] bool ReadyForRetirement() const noexcept;
    [[nodiscard]] bool IsDispatching() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
