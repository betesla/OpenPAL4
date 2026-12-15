#pragma once
#include <cstdint>
#include <memory>

namespace pal4::portable {class CombatStartOwner;class CombatActorStartFactory;class CombatActorEffectOwner;class CombatTaskQueue;}
namespace pal4::sdl_game {
struct ChapterCombatPlatformInputs;
class ChapterCombatPlatform;
class ChapterCombatLiveBattle;

// Encounter-owned visual/UI lifecycle. A provider must create real owners;
// absence is an error, not a signal to skip any battle phase.
struct ChapterCombatStagedContext {
    ChapterCombatPlatformInputs& inputs;
    portable::CombatStartOwner& start;
    portable::CombatActorStartFactory& actors;
    portable::CombatActorEffectOwner& effects;
    portable::CombatTaskQueue& tasks;
    ChapterCombatPlatform& platform;
};
class IChapterCombatStagedServices {
public:
    virtual ~IChapterCombatStagedServices()=default;
    virtual void CreateVisuals()=0;
    virtual void CreateBattle()=0;
    virtual void CloseGameplayUi()=0;
    virtual void CloseBattle()=0;
    virtual void RetireBattle()=0;
    virtual void ReleaseBattle()=0;
    virtual void CloseVisuals()=0;
    virtual bool HasVisuals()const noexcept=0;
    virtual bool HasGameplayUi()const noexcept=0;
    virtual ChapterCombatLiveBattle* Battle()const noexcept=0;
    virtual void DispatchConsole(std::uint32_t,std::uint32_t)=0;
    virtual void ShowImmunity(std::uint32_t actor)=0;
};
std::unique_ptr<IChapterCombatStagedServices> CreateSdlCombatStagedServices(ChapterCombatStagedContext);
}
