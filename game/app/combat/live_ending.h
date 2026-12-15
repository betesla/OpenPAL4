#pragma once
#include <memory>
#include <optional>
#include <cstdint>
class ChapterCombatUi;class ChapterCombatConsoleVisuals;
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
struct ChapterHost;struct OriginalDatabaseCatalogs;
class ChapterCombatSystemOwner;class ChapterCombatGameStats;class CombatSkillSystemOwner;class CombatFormulaCatalog;
}
namespace pal4::sdl_game {
class ChapterCombatPlatform;class ChapterCombatLiveBattle;class ChapterCombatSystemEnd;class ChapterCombatRenderHooksOwner;
struct ChapterCombatLiveEndingInputs {
    portable::ChapterHost& host;ChapterCombatUi& ui;ChapterCombatConsoleVisuals& visuals;
    ChapterCombatPlatform& platform;ChapterCombatLiveBattle& battle;ChapterCombatSystemEnd& end;
    portable::ChapterCombatSystemOwner& system;portable::ChapterCombatGameStats& stats;
    portable::CombatSkillSystemOwner& skills;const portable::CombatFormulaCatalog& formulas;
    const portable::OriginalDatabaseCatalogs& database;NativeScriptEventRouter& router;ChapterCombatRenderHooksOwner& hooks;
};
// Construct after the staged battle and real End owner. Tick only after the
// entire Combat frame returns; all inputs must remain live until Close.
class ChapterCombatLiveEnding final {
public:
    explicit ChapterCombatLiveEnding(ChapterCombatLiveEndingInputs);
    ~ChapterCombatLiveEnding();
    ChapterCombatLiveEnding(const ChapterCombatLiveEnding&)=delete;
    ChapterCombatLiveEnding& operator=(const ChapterCombatLiveEnding&)=delete;
    void Tick(float elapsed);
    void Close();
    bool Finished()const noexcept;
    std::optional<std::uint32_t> ResultStep()const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
