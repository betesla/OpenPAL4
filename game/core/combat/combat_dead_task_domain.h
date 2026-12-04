#pragma once
#include "core/combat/native_combat_task_domain.h"
#include "core/combat/combat_miss_actions.h"
#include <cstdint>
#include <memory>
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorRegistry;class CombatSkillExecution;
class CombatActorActionEvents;class CombatActorStateQueries;class CombatTaskQueue;
class EffectPlayback;
class ICombatDeathLifecycle {
public:
    virtual ~ICombatDeathLifecycle()=default;
    virtual void BecomeDead(std::uint32_t actor,std::uint32_t cause)=0;
};
// Queue and all borrowed services must outlive this owner and its tasks.
class CombatDeadTaskDomain final:public pal4::INativeCombatTaskDomain,public ICombatReactionDeathTasks {
public:
    CombatDeadTaskDomain(ChapterCombatSystemOwner&,CombatActorRegistry&,CombatSkillExecution&,
        CombatActorActionEvents&,CombatActorStateQueries&,CombatTaskQueue&,ICombatDeathLifecycle&,
        EffectPlayback* effects=nullptr);
    ~CombatDeadTaskDomain() override;
    void Close();
    std::uint32_t Create(std::uint32_t actor,std::uint32_t cause);
    // The turn event supplies the same live actor as victim and cause.
    void PublishTurnDeath(std::uint32_t actor,std::uint32_t task);
    // Dead owns the unpublished successor until its result transfers it.
    void AttachSuccessor(std::uint32_t dead,std::uint32_t successor,pal4::INativeCombatTaskDomain& owner);
    std::uint32_t CreateWoundedSuccessor(std::uint32_t,bool) override;
    std::uint32_t CreateFendOffSuccessor(std::uint32_t,bool) override;
    std::uint32_t CompleteFinalHit(std::uint32_t) override;
    void ProcessDeadEffect(std::uint32_t) override;
    void StartFade(std::uint32_t) override;
    void UpdateFade(std::uint32_t,float) override;
    bool Owns(std::uint32_t) const noexcept override;
    bool Ready(std::uint32_t) const override;
    bool Enabled(std::uint32_t) const override;
    void SetEnabled(std::uint32_t,bool) override;
    std::uint32_t Identity(std::uint32_t) const override;
    bool Processed(std::uint32_t) const override;
    void Prepare(std::uint32_t) override;
    void BeginWaiting(std::uint32_t) override;
    void Update(std::uint32_t,float) override;
    void Stop(std::uint32_t) override;
    std::uint32_t ResultEvent(std::uint32_t) override;
    void Cancel(std::uint32_t) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
