#pragma once
#include "core/combat/native_combat_task_domain.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorRegistry;class CombatTaskQueue;class CombatSkillSystemOwner;
class CombatReactionOwner;class CombatMessageActionOwner;class ICombatFendOffServices;class CombatActorActionEvents;
// The position and restore callbacks operate on the current Player formation
// and model owner. Bind this domain while the shared battle queue is idle.
class CombatWinActions final:public pal4::INativeCombatTaskDomain {
public:
    using Position=std::function<std::array<float,3>(std::uint32_t)>;
    using RestoreModel=std::function<void(std::uint32_t)>;
    CombatWinActions(ChapterCombatSystemOwner&,CombatActorRegistry&,CombatSkillSystemOwner&,
        CombatReactionOwner&,CombatMessageActionOwner&,ICombatFendOffServices&,CombatTaskQueue&,CombatActorActionEvents&,Position,RestoreModel);
    ~CombatWinActions() override;
    void Close();
    std::uint32_t Create(std::uint32_t actor);
    std::uint32_t CreateLevelUp(std::uint32_t actor);
    void Discard(std::uint32_t task);
    bool Owns(std::uint32_t)const noexcept override;bool Ready(std::uint32_t)const override;
    bool Enabled(std::uint32_t)const override;void SetEnabled(std::uint32_t,bool)override;
    std::uint32_t Identity(std::uint32_t)const override;bool Processed(std::uint32_t)const override;
    void Prepare(std::uint32_t)override;void BeginWaiting(std::uint32_t)override;
    void Update(std::uint32_t,float)override;void Stop(std::uint32_t)override;
    std::uint32_t ResultEvent(std::uint32_t)override;void Cancel(std::uint32_t)override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
