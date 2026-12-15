#pragma once
#include "core/combat/combat_ending_task_sequence.h"
#include "core/combat/native_combat_task_domain.h"
#include "core/characters/player.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
class ICombatEndingWindowPort;
namespace pal4::portable {class CombatStartOwner;class ChapterCombatSystemOwner;class SoundServices;}
struct ChapterCombatEndingTaskServices {
    std::function<void()> score_text;
    std::function<void(std::uint32_t)> rank_icon;
    std::function<void(std::uint32_t,std::int32_t,std::uint32_t,std::uint32_t,std::uint32_t)> level_up;
    std::function<void(std::uint32_t)> finish;
};
class ChapterCombatEndingTasks final:public pal4::INativeCombatTaskDomain {
public:
    ChapterCombatEndingTasks(ICombatEndingWindowPort&,pal4::portable::CombatStartOwner&,
        pal4::portable::ChapterCombatSystemOwner&,pal4::portable::SoundServices&,
        std::span<const pal4::portable::UpgradeRecord>,ChapterCombatEndingTaskServices);
    ~ChapterCombatEndingTasks() override;
    std::uint32_t CreateSequence();
    std::uint32_t CreateChild(pal4::CombatEndingTaskType);
    void ConfigureWord(std::uint32_t,std::size_t,std::uint32_t);
    void ConfigureByte(std::uint32_t,std::size_t,std::uint8_t);
    std::uint32_t Word(std::uint32_t,std::size_t) const;
    void Add(std::uint32_t,std::uint32_t,std::string_view,float);
    void DestroyChild(std::uint32_t);
    bool Owns(std::uint32_t)const noexcept override;
    bool Ready(std::uint32_t)const override;
    bool Enabled(std::uint32_t)const override;
    void SetEnabled(std::uint32_t,bool) override;
    void DisableForReset(std::uint32_t) override;
    std::uint32_t Identity(std::uint32_t)const override;
    bool Processed(std::uint32_t)const override;
    void Prepare(std::uint32_t) override;
    void BeginWaiting(std::uint32_t) override;
    void Update(std::uint32_t,float) override;
    void Stop(std::uint32_t) override;
    std::uint32_t ResultEvent(std::uint32_t) override;
    void Cancel(std::uint32_t) override;
    void Close();
    bool UsesWindow(const ICombatEndingWindowPort&) const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
