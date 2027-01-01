#pragma once
#include "core/combat/native_combat_task_domain.h"
#include "core/combat/combat_normal_attack_effects.h"
#include <cstdint>
#include <memory>
#include <stdexcept>
namespace pal4::portable {
// Sizes accepted for real GOM reaction children; parent images have a separate owner.
constexpr bool CombatReactionChildSizeSupported(std::uint32_t bytes) noexcept {
    return bytes==64u || bytes==68u || bytes==80u || bytes==84u || bytes==100u || bytes==216u;
}

class ChapterCombatSystemOwner; class CombatActorRegistry; class CombatSkillExecution;
class CombatSkillSystemOwner; class CombatTaskQueue; class CombatReactionOwner;
class ICombatActorEventDispatcher;
class CombatActorStateQueries; class CombatActorActionEvents; class SoundServices;
class CombatMessageActionOwner; class ICombatMessageActionServices;
class CombatActorEffectOwner;class EffectPlayback;
class ICombatFendOffServices {
public:
    virtual ~ICombatFendOffServices()=default;
    virtual void RefreshMotion(std::uint32_t actor,std::uint32_t flag)=0;
    virtual ICombatMessageActionServices& MessageServices(std::uint32_t task)=0;
};
class ICombatReactionDeathTasks {
public:
    virtual ~ICombatReactionDeathTasks()=default;
    // Returns a task owned by an already-bound death domain on the same queue.
    virtual std::uint32_t CreateWoundedSuccessor(std::uint32_t parent,bool quick)=0;
    virtual std::uint32_t CreateFendOffSuccessor(std::uint32_t parent,bool quick)=0;
    virtual std::uint32_t CompleteFinalHit(std::uint32_t){throw std::logic_error("FinalHit completion is not bound");}
    virtual void ProcessDeadEffect(std::uint32_t){throw std::logic_error("FinalHit death effect is not bound");}
    virtual void StartFade(std::uint32_t){throw std::logic_error("FinalHit fade is not bound");}
    virtual void UpdateFade(std::uint32_t,float){throw std::logic_error("FinalHit fade is not bound");}
};

// All borrowed owners, including the queue, outlive this domain. Bind/retire
// it only while the queue is empty; registered tasks own participant leases.
class CombatMissActions final : public pal4::INativeCombatTaskDomain, public ICombatReactionTasks {
public:
    [[nodiscard]] bool IsWounded(std::uint32_t task) const;
    CombatMissActions(ChapterCombatSystemOwner&,CombatActorRegistry&,CombatSkillSystemOwner&,
        CombatSkillExecution&,CombatReactionOwner&,ICombatActorEventDispatcher&,CombatTaskQueue&);
    ~CombatMissActions() override;
    void Close();
    CombatMissActions(const CombatMissActions&)=delete;
    CombatMissActions& operator=(const CombatMissActions&)=delete;
    std::uint8_t Register(std::uint32_t source,std::uint32_t target);
    std::uint8_t RegisterMiss(std::uint32_t source,std::uint32_t target) override;
    // Bind once before creating Wounded tasks. All services outlive this owner.
    void BindWounded(CombatActorStateQueries&,CombatActorActionEvents&,SoundServices&,
                     ICombatReactionDeathTasks&);
    // Returns an owned, unqueued successor for the attack task queue.
    std::uint32_t CreateWounded(std::uint32_t target,std::uint32_t source);
    std::uint8_t RegisterWounded(std::uint32_t target,std::uint32_t source) override;
    void BindFendOff(CombatActorStateQueries&,CombatActorActionEvents&,
                     ICombatReactionDeathTasks&,CombatMessageActionOwner&,ICombatFendOffServices&);
    void BindFinalHit(EffectPlayback&,CombatActorEffectOwner&);
    std::uint8_t RegisterFendOff(std::uint32_t source,std::uint32_t target) override;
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
