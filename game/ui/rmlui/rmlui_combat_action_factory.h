#pragma once

#include "rmlui_combat_session.h"

namespace pal4 {class DialogManagerState;}
namespace pal4::portable {
class ChapterCombatBattleSession;
class ChapterCombatTimedEvents;
class CombatPlayerStateEvents;
class CombatSkillExecution;
class CombatStartOwner;
class PlayerRoster;
class TutorialServices;
}
namespace pal4::sdl_game {
class ChapterCombatLiveBattle;

struct RmlCombatStagedPageOwners {
    portable::ChapterCombatTimedEvents& timers;
    portable::PlayerRoster& party;
    portable::CombatPlayerStateEvents& playerEvents;
    // Both getters return the same staged encounter until its UI is closed.
    std::function<portable::ChapterCombatBattleSession*()> battle;
    std::function<ChapterCombatLiveBattle*()> live;
    std::function<portable::CombatSkillExecution&()> skills;
    std::function<void()> statusClick;
};

// Supplies staged Main, Action and Role input and refreshes the Main sequence.
// Call PublishStagedPages after stage/battle publication, before actor UI events.
// Destroy the returned session before retiring any borrowed encounter owner.
std::unique_ptr<RmlCombatSession> CreateRmlCombatSessionWithAction(
    RmlChapterUi&,RmlCombatPages&,portable::ChapterCombatSystemOwner&,NativeScriptEventRouter&,
    portable::CombatStartOwner&,RmlCombatStagedPageOwners,
    portable::TutorialServices&,const DialogManagerState&,
    portable::UiReader,RmlCombatSessionServices);
}
