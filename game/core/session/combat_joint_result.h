#pragma once
#include "core/combat/combat_console.h"
#include <functional>
#include <memory>
#include <utility>
class ChapterCombatUi;
namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable { class ChapterCombatSystemOwner; class CombatAttackActions; class CombatActorRegistry; class ICombatActorEventDispatcher; class CombatJointEventOwner; }

// Decodes only live typed joint response records from the real producer.
class ChapterCombatJointResult final:public pal4::ICombatConsoleResultRuntime {
public:
    struct Presentation {
        std::uint32_t console;
        std::function<bool()> presented;
        std::function<void(bool)> showHint;
        std::function<bool(bool)> hintVisible;
        // Optional native click subscription. Rml dispatches Click directly.
        std::function<std::function<void()>(std::function<bool()>)> connectClick;
    };
    ChapterCombatJointResult(Presentation,pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatActorRegistry&,pal4::portable::CombatAttackActions&,
        pal4::portable::ICombatActorEventDispatcher&,pal4::NativeScriptEventRouter&,pal4::portable::CombatJointEventOwner&);
    ChapterCombatJointResult(ChapterCombatUi&,pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatActorRegistry&,pal4::portable::CombatAttackActions&,
        pal4::portable::ICombatActorEventDispatcher&,pal4::NativeScriptEventRouter&,pal4::portable::CombatJointEventOwner&);
    ~ChapterCombatJointResult() override;
    ChapterCombatJointResult(const ChapterCombatJointResult&)=delete;
    ChapterCombatJointResult& operator=(const ChapterCombatJointResult&)=delete;
    void Bind();
    void Unbind();
    bool Click();
    std::uint32_t ReadWord(std::uint32_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    void SetVisible(std::uint32_t,bool) override;
    std::uint32_t ActorFromEvent(std::uint32_t) override;
    std::uint32_t CombatSystem() override;
    bool IsVisible(std::uint32_t,bool) override;
    std::uint32_t ActorManager() override;
    std::uint32_t CreateCombatAction(std::uint32_t,std::uint32_t,std::uint32_t) override;
    void RegisterCombatAction(std::uint32_t,std::uint32_t) override;
    std::uint32_t CompleteCombatResult(std::uint32_t,std::uint32_t) override;
    std::uint8_t DispatchSelectJoinAttack(std::uint32_t,std::uint32_t,std::uint32_t) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
