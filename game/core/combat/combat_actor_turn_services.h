#pragma once
#include "core/combat/combat_system_manager_events.h"
#include "core/characters/actor_manager_combat_event.h"
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorRegistry;class CombatActorStartMotion;
class CombatSystemManagerAoERuntime;class CombatJointEventOwner;
class CombatSkillExecution;class CombatDeathStateReset;
class CombatActorActionEvents;class CombatDeadTaskDomain;
class ICombatQuickEndFled;

struct CombatTurnDeathBindings {
    CombatActorActionEvents* events{};
    CombatDeadTaskDomain* tasks{};
};

class ICombatTurnStateRuntime:public pal4::IActorManagerTurnStateRuntime,public pal4::IActorManagerTurnAlphaRuntime {
public:
    virtual void Begin(std::uint32_t actor,std::uint32_t image)=0;
    virtual void End() noexcept=0;
};

// The actual actor-turn and animation runtimes must resolve Motion's actor
// images and own their state, skill, death and render queue side effects.
class CombatActorTurnServices final:public ICombatTurnDispatcher {
public:
    CombatActorTurnServices(CombatActorRegistry&,CombatSystemManagerEvents&,
        ChapterCombatSystemOwner&,CombatActorStartMotion&,CombatSystemManagerAoERuntime&,
        CombatJointEventOwner&,ICombatTurnStateRuntime&,ICombatTurnStateRuntime* monster_state=nullptr,
        ICombatQuickEndFled* player_fled=nullptr,std::function<void(std::uint32_t)> pending_monster_record={});
    ~CombatActorTurnServices() override;
    CombatActorTurnServices(const CombatActorTurnServices&)=delete;
    CombatActorTurnServices& operator=(const CombatActorTurnServices&)=delete;
    float Rate(std::uint32_t actor) override;
    void SetProgress(std::uint32_t actor,float value) override;
    void StartTurn(std::uint32_t actor) override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};

// Real bounded Player turn state. Nonempty skill/status remains subject to
// the original property and skill owners available for the actor.
class CombatActorTurnState final:public ICombatTurnStateRuntime {
public:
    CombatActorTurnState(CombatActorRegistry&,CombatSystemManagerEvents&,CombatActorStartMotion&,
                         CombatSkillExecution&,CombatDeathStateReset&,CombatTurnDeathBindings={});
    ~CombatActorTurnState() override;
    void Begin(std::uint32_t,std::uint32_t) override;
    void End() noexcept override;
    std::uint32_t ReadWord(std::uint32_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    void SetStateZero(std::uint32_t) override;
    void CountScriptProperties(std::uint32_t,std::uint32_t) override;
    void InvokeActorSlot260(std::uint32_t,std::uint32_t,std::uint32_t) override;
    void ProcessDynamicList(std::uint32_t,std::uint32_t) override;
    bool ObjectCheckState3(std::uint32_t) override;
    void HandleEvent14(std::uint32_t,std::uint32_t,std::uint32_t) override;
    std::uint32_t ScriptCombatDead(std::uint32_t) override;
    void RegisterActorEvent(std::uint32_t) override;
    std::uint32_t InvokeActorSlot152(std::uint32_t) override;
    std::uint32_t CombatActorDataPtr() override;
    std::uint32_t InvokeChildSlot(std::uint32_t,std::uint32_t,std::uint32_t) override;
    std::uint32_t SetAlpha(std::uint32_t,float,std::uint32_t) override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
