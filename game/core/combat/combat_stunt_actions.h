#pragma once
#include "core/combat/combat_skill_quote.h"
#include "core/combat/combat_view_action.h"
#include "core/combat/native_combat_task_domain.h"
#include "core/combat/combat_ai_actions.h"
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorRegistry;class CombatSkillSystemOwner;class CombatSkillExecution;
class CombatActorActionEvents;class CombatStuntActorEvents;class CombatPlayerStateEvents;class CombatMonsterStateEvents;
class ICombatNormalAttackActorServices;class ICombatReactionTasks;class CombatActorEffectOwner;class EffectPlayback;
class CombatMessageActionOwner;class CombatEffectMessageOwner;class CombatTaskQueue;struct OriginalCombatData;
class CombatActorStateQueries;
class CombatActorStartMotion;
class CombatFormulaCatalog;class Inventory;
struct CombatStuntActionDependencies {
    ChapterCombatSystemOwner& system;CombatActorRegistry& actors;CombatSkillSystemOwner& skill_system;
    CombatSkillExecution& skills;CombatActorActionEvents& actions;CombatStuntActorEvents& stunt_events;
    CombatPlayerStateEvents& player_events;CombatMonsterStateEvents& monster_events;
    ICombatNormalAttackActorServices& state;ICombatReactionTasks& reactions;CombatActorEffectOwner& attachments;CombatActorStartMotion& motion;
    CombatActorStateQueries& state_queries;
    EffectPlayback& effects;CombatMessageActionOwner& messages;CombatEffectMessageOwner& effect_messages;
    pal4::NativeScriptEventRouter& router;CombatTaskQueue& queue;const OriginalCombatData& data;float& frame_scale;
    std::function<void(std::uint32_t)> reset_player_model;
    std::function<void(std::uint32_t,std::uint32_t)> refresh_motion;
    std::function<std::uint32_t(std::uint32_t,std::uint32_t)> create_dead;
    std::function<void(std::uint32_t,std::uint32_t,pal4::INativeCombatTaskDomain&)> attach_dead;
    std::function<void(std::uint32_t)> cancel_dead;
    std::function<std::uint32_t(std::uint32_t)> register_task;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> observe_impact;
    std::function<void(std::uint32_t)> observe_completion;
    Inventory* inventory{};
    CombatStageEntry* stage{};
    const CombatFormulaCatalog* formulas{};
    std::function<void(std::uint32_t,std::uint32_t)> notify_unready{};
};
// Owns the original Quick and animated Stunt action sequences.
// The queue and all dependency owners must outlive this domain.
class CombatStuntActions final:public pal4::INativeCombatTaskDomain,public ICombatAiTaskDomains {
public:
    [[nodiscard]] CombatViewAction ViewAction(std::uint32_t task) const;
    explicit CombatStuntActions(CombatStuntActionDependencies);
    ~CombatStuntActions() override;
    void Close();
    std::uint32_t CreateSkill(CombatAiSkillKind,std::uint32_t,std::uint32_t,std::uint32_t) override;
    [[nodiscard]] std::optional<CombatSkillQuote> Preview(std::uint32_t skill,std::uint32_t source) const;
    [[nodiscard]] bool CanPlayerUse(std::uint32_t skill,std::uint32_t source) const;
    std::uint32_t CreateFlee(std::uint32_t) override;
    std::string_view Name(std::uint32_t) override;
    bool Publish(std::uint32_t) override;
    void Discard(std::uint32_t) override;
    bool Owns(std::uint32_t)const noexcept override;bool Ready(std::uint32_t)const override;
    [[nodiscard]] bool OwnsRecord(std::uint32_t) const noexcept;
    bool Enabled(std::uint32_t)const override;void SetEnabled(std::uint32_t,bool)override;
    std::uint32_t Identity(std::uint32_t)const override;bool Processed(std::uint32_t)const override;
    void Prepare(std::uint32_t)override;void BeginWaiting(std::uint32_t)override;
    void Update(std::uint32_t,float)override;void Stop(std::uint32_t)override;
    std::uint32_t ResultEvent(std::uint32_t)override;void Cancel(std::uint32_t)override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
