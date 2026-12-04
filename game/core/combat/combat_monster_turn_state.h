#pragma once
#include "core/combat/combat_actor_turn_services.h"
#include <memory>
namespace pal4::portable {
class CombatMonsterTurnState final:public ICombatTurnStateRuntime {
public:
    CombatMonsterTurnState(CombatActorRegistry&,CombatSystemManagerEvents&,CombatActorStartMotion&,
                           CombatSkillExecution&,CombatDeathStateReset&,CombatTurnDeathBindings={});
    ~CombatMonsterTurnState() override;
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
