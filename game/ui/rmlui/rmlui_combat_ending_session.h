#pragma once
#include "../../app/combat/ending_level_up.h"
#include "rmlui_combat_ending_window.h"
#include "core/combat/rewards.h"
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
class ChapterCombatEndingTasks;
namespace pal4::portable {class ChapterCombatGameStats;class ChapterCombatTimedEvents;class CombatTaskQueue;class SoundServices;struct ControlPointerEvent;}
namespace pal4::sdl_game {


struct RmlCombatEndingSessionInputs {
    ICombatSystemUiRuntime& ui;
    RmlCombatPages& pages;
    RmlCombatActivities& activities;
    portable::UiReader reader;
    RmlCombatEndingWindowServices windowServices;
    ChapterCombatEndingLevelUpHints levelHints;
    pal4::portable::ChapterCombatSystemOwner& system;pal4::portable::ChapterCombatGameStats& stats;
    pal4::portable::CombatStartOwner& start;pal4::portable::CombatSkillSystemOwner& skills;
    pal4::portable::CombatSkillExecution& execution;const pal4::portable::CombatFormulaCatalog& formulas;
    pal4::portable::GameDataEntries& game;pal4::portable::Inventory& inventory;pal4::portable::PlayerRoster& players;
    pal4::portable::PlayerEquipment& equipment;const pal4::portable::EquipmentCatalog& equipment_catalog;
    const pal4::portable::OriginalDatabaseCatalogs& database;std::span<const pal4::portable::UpgradeRecord> upgrades;
    pal4::portable::ChapterCombatTimedEvents& timers;pal4::portable::CombatTaskQueue& battle;
    pal4::portable::SoundServices& sound;pal4::NativeScriptEventRouter& router;
    IChapterCombatEndingActorServices& actor_services;ChapterCombatEndingLevelUpActions level_actions;
    std::function<std::uint32_t()> focus_actor;
    std::function<void()> score_visual;
    std::function<void(std::uint32_t,ChapterCombatEndingTasks&,ICombatEndingWindowPort&)> rank_visual;
    std::function<void(std::string_view,std::string_view,float,float,float)> defeat_visual;
};

// All borrowed services outlive the session. Tick after battle queue Update.
class RmlCombatEndingSession final {
public:
    explicit RmlCombatEndingSession(RmlCombatEndingSessionInputs);
    ~RmlCombatEndingSession();
    void Tick(float elapsed);
    void SetVisible(bool);
    bool Key(std::uint32_t);
    bool Pointer(const portable::ControlPointerEvent&);
    std::optional<std::uint32_t> ResultStep() const;
    std::optional<std::uint32_t> TakeEndRequest();
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
