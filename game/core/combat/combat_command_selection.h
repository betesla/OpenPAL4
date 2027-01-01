#pragma once
#include "core/combat/combat_skill_quote.h"
#include "core/combat/combat_action_dispatcher.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <functional>

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ObjectMemory;
class CombatActorRegistry;

// The stage service supplies the current actor's actual attack mode and the
// first opposing stage member. Returned identities belong to the registry.
class ICombatAttackSelection {
public:
    virtual ~ICombatAttackSelection() = default;
    virtual std::uint32_t AttackMode(std::uint32_t actor) = 0;
    virtual std::optional<std::uint32_t> FirstOpposingActor(std::uint32_t actor) = 0;
};

// Synchronous record lifetime: ReadWord is valid only inside a typed event
// callback from this instance, including nested target-event callbacks.
class CombatCommandSelection final {
public:
    CombatCommandSelection(ObjectMemory&, CombatActorRegistry&,
                           NativeScriptEventRouter&, ICombatAttackSelection&);
    ~CombatCommandSelection();
    CombatCommandSelection(const CombatCommandSelection&) = delete;
    CombatCommandSelection& operator=(const CombatCommandSelection&) = delete;
    void DispatchAttack(std::uint32_t actor);
    void DispatchMagic(std::uint32_t actor,std::uint32_t magic);
    void DispatchStunt(std::uint32_t actor,std::uint32_t stunt);
    void DispatchItem(std::uint32_t actor,std::uint32_t item);
    void DispatchDefend(std::uint32_t actor);
    void DispatchFlee(std::uint32_t actor);
    void BindResourceCommand(CombatActionKind,std::function<bool(std::uint32_t)> validate,
        std::function<std::uint32_t(std::uint32_t)> target_mode,
        std::function<std::uint32_t(std::uint32_t)> command_type,
        std::function<bool(std::uint32_t,std::uint32_t)> can_use={});
    void BindResourcePreview(CombatActionKind,CombatSkillPreview);
    [[nodiscard]] std::optional<CombatSkillQuote> PreviewResource(CombatActionKind,std::uint32_t actor,std::uint32_t id)const;
    void UnbindResourceCommand(CombatActionKind);
    [[nodiscard]] bool CanUseResource(CombatActionKind,std::uint32_t actor,std::uint32_t id) const;
    [[nodiscard]] std::uint32_t ResourceTargetMode(CombatActionKind,std::uint32_t id) const;
    [[nodiscard]] std::uint32_t ResourceCommandType(CombatActionKind,std::uint32_t id) const;
    void BindMagic(std::function<bool(std::uint32_t)> validate,
                   std::function<std::uint32_t(std::uint32_t)> target_mode,
                   std::function<std::uint32_t(std::uint32_t)> command_type);
    void UnbindMagic();
    [[nodiscard]] std::uint32_t MagicTargetMode(std::uint32_t magic) const;
    [[nodiscard]] std::uint32_t MagicCommandType(std::uint32_t magic) const;
    [[nodiscard]] std::uint32_t ReadWord(std::uint32_t record, std::uint32_t offset) const;
    [[nodiscard]] bool OwnsCurrentPayload(std::uint32_t record) const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
