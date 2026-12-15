#pragma once
#include "core/combat/combat_console.h"
#include <functional>
#include <memory>
class ChapterUiFrameManager;
class ChapterCombatPlayerReady;
namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable { class CombatStartOwner; class CombatTargetCommandOwner; class ChapterCombatSystemOwner; class ICombatActorEventDispatcher; class CombatActorActionEvents; class ChapterCombatStatsActors; class CombatJointEventOwner; class CombatAttackActions; }

// The typed owners outlive the returned callback. Foreign and expired records
// are rejected; no arithmetic conversion of a facet to an actor ID is used.
std::function<std::uint32_t(std::uint32_t)> MakeCombatUiActorDecoder(
    pal4::portable::CombatActorActionEvents&,pal4::portable::ChapterCombatStatsActors&,pal4::portable::CombatJointEventOwner&);

// All owners, including the real joint/result runtime, outlive this adapter.
class ChapterCombatMainInput final:public pal4::ICombatConsoleEventRuntime {
public:
    ChapterCombatMainInput(ChapterUiFrameManager&,pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatStartOwner&,pal4::portable::CombatTargetCommandOwner&,
        pal4::NativeScriptEventRouter&,pal4::portable::ICombatActorEventDispatcher&,pal4::ICombatConsoleResultRuntime&,
        pal4::portable::CombatJointEventOwner&);
    ~ChapterCombatMainInput() override;
    // Both owners must outlive this binding and all synchronous dispatches.
    void BindRepeatAction(ChapterCombatPlayerReady&,pal4::portable::CombatAttackActions&);
    void UnbindRepeatAction();
    ChapterCombatMainInput(const ChapterCombatMainInput&)=delete;
    ChapterCombatMainInput& operator=(const ChapterCombatMainInput&)=delete;
    std::uint32_t ReadWord(std::uint32_t) override;
    void DispatchInputEvent(std::string_view,std::uint32_t,std::uint32_t) override;
    void DispatchActorEvent(std::string_view,std::uint32_t,std::uint32_t) override;
    pal4::ICombatConsoleResultRuntime& ResultRuntime() override;
    std::unique_ptr<pal4::ICombatConsoleActorIterator> RoleActors() override;
    std::uint32_t CombatSystem() override;
    void StartCombat(std::uint32_t) override;
    void ConfirmCombat(std::uint32_t) override;
    std::uint32_t CurrentTarget(std::uint32_t) override;
    std::unique_ptr<pal4::ICombatConsoleActorIterator> TargetCandidates(std::uint32_t) override;
    bool IsValidTarget(std::uint32_t,std::uint32_t) override;
    std::int32_t ActorOrder(std::uint32_t) override;
    void SelectTarget(std::uint32_t,std::uint32_t) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
