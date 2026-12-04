#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ChapterCombatSystemOwner;
class CombatActorRegistry;
class CombatCommandSelection;
class CombatJointEventOwner;
class CombatTargetCommandOwner;
struct ControlPointerEvent;

// Presentation and target services are encounter-owned and outlive this controller.
struct CombatActionControllerBindings {
    std::function<void(bool)> show;
    std::function<void(bool)> enable_attack;
    std::function<void(unsigned)> tutorial;
    std::function<bool(std::uint32_t)> can_attack;
    // Handles keys while Action is closed and a real target selection is active.
    std::function<bool(std::uint32_t)> target_key;
    std::function<bool(std::string_view,std::uint32_t)> open_selector;
    std::function<bool(std::string_view,std::uint32_t)> enable_command;
    std::function<void(std::string_view,bool,bool)> present_command;
};

bool HandleCombatActionTargetKey(CombatTargetCommandOwner&,ChapterCombatSystemOwner&,
                                 CombatJointEventOwner&,std::uint32_t source_scan_code);

class CombatActionController final {
public:
    CombatActionController(NativeScriptEventRouter&,CombatActorRegistry&,CombatJointEventOwner&,
                           CombatCommandSelection&,CombatActionControllerBindings);
    ~CombatActionController();
    CombatActionController(const CombatActionController&)=delete;
    CombatActionController& operator=(const CombatActionController&)=delete;
    void Close();
    [[nodiscard]] std::optional<std::uint32_t> CurrentActor() const noexcept;
    bool Pointer(const ControlPointerEvent&);
    bool Key(std::uint32_t source_scan_code);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
