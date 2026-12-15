#pragma once

#include "core/combat/combat_system_ui.h"
#include <stdexcept>

namespace pal4::sdl_game {
// Stable identity for services constructed before the live Rml session.
class RmlCombatRuntimeSlot final : public ICombatSystemUiRuntime {
    ICombatSystemUiRuntime* target_{};
    ICombatSystemUiRuntime& Target() const {
        if (!target_) throw std::logic_error("Rml Combat runtime is not bound");
        return *target_;
    }
public:
    void Bind(ICombatSystemUiRuntime& target) {
        if (target_ || &target == this) throw std::logic_error("Rml Combat runtime already bound or recursive");
        target_ = &target;
    }
    void Unbind(ICombatSystemUiRuntime& target) noexcept { if (target_ == &target) target_ = nullptr; }
    std::uint32_t ReadWord(std::uint32_t a) override { return Target().ReadWord(a); }
    void WriteWord(std::uint32_t a,std::uint32_t v) override { Target().WriteWord(a,v); }
    std::uint8_t ReadByte(std::uint32_t a) override { return Target().ReadByte(a); }
    void ProcessUiEvent(std::string_view n,std::uint32_t e,std::uint32_t p) override { Target().ProcessUiEvent(n,e,p); }
    std::uint32_t FindFrame(std::string_view n) override { return Target().FindFrame(n); }
    std::uint32_t CreateHintWindow(std::uint32_t v) override { return Target().CreateHintWindow(v); }
    void CleanupHintWindow(std::uint32_t w) override { Target().CleanupHintWindow(w); }
    std::uint32_t GetConsole() override { return Target().GetConsole(); }
    void UnsubscribeConsoleEvents(std::uint32_t c) override { Target().UnsubscribeConsoleEvents(c); }
    std::uint32_t GetActorManager() override { return Target().GetActorManager(); }
    void DispatchActorEvent36(std::uint32_t c) override { Target().DispatchActorEvent36(c); }
    void SyncPlayers() override { Target().SyncPlayers(); }
    void EndCombat(std::uint32_t o) override { Target().EndCombat(o); }
    std::uint32_t DispatchScriptEvent(std::string_view n,std::uint32_t p) override { return Target().DispatchScriptEvent(n,p); }
};
}
