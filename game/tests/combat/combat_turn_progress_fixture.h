#pragma once
#include "core/combat/combat_actor_turn_services.h"
#include <stdexcept>

struct UnusedCombatTurnState final:pal4::portable::ICombatTurnStateRuntime {
    [[noreturn]] static void Unexpected(){throw std::logic_error("turn state used during progress-only fixture");}
    void Begin(std::uint32_t,std::uint32_t)override{Unexpected();}
    void End() noexcept override{}
    std::uint32_t ReadWord(std::uint32_t)override{Unexpected();}
    void WriteWord(std::uint32_t,std::uint32_t)override{Unexpected();}
    void SetStateZero(std::uint32_t)override{Unexpected();}
    void CountScriptProperties(std::uint32_t,std::uint32_t)override{Unexpected();}
    void InvokeActorSlot260(std::uint32_t,std::uint32_t,std::uint32_t)override{Unexpected();}
    void ProcessDynamicList(std::uint32_t,std::uint32_t)override{Unexpected();}
    bool ObjectCheckState3(std::uint32_t)override{Unexpected();}
    void HandleEvent14(std::uint32_t,std::uint32_t,std::uint32_t)override{Unexpected();}
    std::uint32_t ScriptCombatDead(std::uint32_t)override{Unexpected();}
    void RegisterActorEvent(std::uint32_t)override{Unexpected();}
    std::uint32_t InvokeActorSlot152(std::uint32_t)override{Unexpected();}
    std::uint32_t CombatActorDataPtr()override{Unexpected();}
    std::uint32_t InvokeChildSlot(std::uint32_t,std::uint32_t,std::uint32_t)override{Unexpected();}
    std::uint32_t SetAlpha(std::uint32_t,float,std::uint32_t)override{Unexpected();}
};
