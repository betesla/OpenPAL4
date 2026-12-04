#pragma once
#include "core/combat/native_combat_task_domain.h"
#include "core/combat/combat_stunt_actions.h"
#include <memory>
namespace pal4::portable {
class CombatMagicActorEvents;class CombatNormalAttackProbability;class CombatStageEntry;class CombatFormulaCatalog;
struct CombatMagicActionDependencies {
    CombatStuntActionDependencies common;CombatMagicActorEvents& magic_events;
    CombatNormalAttackProbability& probability;CombatStageEntry& stage;const CombatFormulaCatalog& formulas;
    std::function<void(std::uint32_t,std::uint32_t)> notify_unready;
};
// Published Magic and its successor share the battle queue and real actors.
class CombatMagicActions final:public pal4::INativeCombatTaskDomain {
public:
    explicit CombatMagicActions(CombatMagicActionDependencies);
    ~CombatMagicActions()override;
    void Close();
    [[nodiscard]] bool SupportsNormal(std::uint32_t magic) const;
    [[nodiscard]] bool CanPlayerUse(std::uint32_t magic,std::uint32_t source) const;
    std::uint32_t Create(std::uint32_t magic,std::uint32_t source,std::uint32_t target);
    void Discard(std::uint32_t task);
    std::string_view Name(std::uint32_t task);
    [[nodiscard]] bool OwnsRecord(std::uint32_t) const noexcept;
    bool Owns(std::uint32_t)const noexcept override;bool Ready(std::uint32_t)const override;
    bool Enabled(std::uint32_t)const override;void SetEnabled(std::uint32_t,bool)override;
    std::uint32_t Identity(std::uint32_t)const override;bool Processed(std::uint32_t)const override;
    void Prepare(std::uint32_t)override;void BeginWaiting(std::uint32_t)override;
    void Update(std::uint32_t,float)override;void Stop(std::uint32_t)override;
    std::uint32_t ResultEvent(std::uint32_t)override;void Cancel(std::uint32_t)override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
