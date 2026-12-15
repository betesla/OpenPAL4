#pragma once

#include "rmlui_combat_ending_session.h"

namespace pal4::portable {struct ChapterHost;class DrawOverlayView;}
namespace pal4::sdl_game {
class ChapterCombatPlatform;
class ChapterCombatLiveBattle;
class ChapterCombatSystemEnd;
class ChapterCombatRenderHooksOwner;

struct RmlCombatLiveEndingInputs {
    portable::ChapterHost& host;
    ICombatSystemUiRuntime& ui;
    RmlCombatPages& pages;
    RmlCombatActivities& activities;
    portable::UiReader reader;
    RmlCombatEndingWindowServices windowHints;
    ChapterCombatEndingLevelUpHints levelHints;
    std::shared_ptr<portable::DrawOverlayView> overlay;
    ChapterCombatPlatform& platform;
    ChapterCombatLiveBattle& battle;
    ChapterCombatSystemEnd& end;
    portable::ChapterCombatSystemOwner& system;
    portable::ChapterCombatGameStats& stats;
    portable::CombatSkillSystemOwner& skills;
    const portable::CombatFormulaCatalog& formulas;
    const portable::OriginalDatabaseCatalogs& database;
    NativeScriptEventRouter& router;
    ChapterCombatRenderHooksOwner& hooks;
};

// Construct in the staged consumer phase. The UI runtime must route
// EndCombat to `end.Run` and own the actual player writeback callback.
class RmlCombatLiveEnding final {
public:
    explicit RmlCombatLiveEnding(RmlCombatLiveEndingInputs);
    ~RmlCombatLiveEnding();
    RmlCombatLiveEnding(const RmlCombatLiveEnding&)=delete;
    RmlCombatLiveEnding& operator=(const RmlCombatLiveEnding&)=delete;
    void SetVisible(bool);
    bool Key(std::uint32_t);
    bool Pointer(const portable::ControlPointerEvent&);
    void Tick(float elapsed);
    bool ConsoleVisualsBound() const noexcept;
    void RenderConsole();
    std::optional<std::uint32_t> ResultStep() const;
    bool Finished() const noexcept;
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
