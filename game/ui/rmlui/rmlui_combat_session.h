#pragma once

#include "rmlui_combat_pages.h"
#include "core/combat/combat_system_ui.h"

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable { class ChapterCombatSystemOwner; }
namespace pal4::sdl_game {
class RmlChapterUi;
class RmlCombatActivities;

// All callbacks borrow the live battle owners and must remain valid until
// Close. A partially configured session cannot be published to the SDL loop.
struct RmlCombatSessionServices {
    std::array<RmlCombatPages::Input,4> pages;
    std::function<void(RmlCombatPages::Page,bool,std::uint32_t)> visibility;
    std::function<bool()> inputActive,choiceVisible;
    std::function<bool(std::uint32_t)> key;
    std::function<bool(std::uint32_t)> selector_key;
    std::function<bool(std::string_view,std::uint32_t)> open_selector,enable_command;
    std::function<void()> close_selector;
    std::function<std::uint32_t(std::uint32_t)> createHint;
    std::function<void(std::uint32_t)> cleanupHint,unsubscribeConsole,endCombat;
    std::function<std::uint32_t()> console;
    std::function<void()> syncPlayers;
    // Refreshes actor-owned page data at most once per rendered UI frame.
    std::function<void(float)> update;
    std::function<void()> publishStagedPages;
    std::function<void()> retireStagedPages;
    std::shared_ptr<portable::ControlPageView> quickView;
    RmlCombatActivities* activities{};
    // Main, Action and Ending handlers. Role remains pointer-driven.
    std::array<std::function<bool(std::uint32_t)>,4> activityKeys;
    std::uint32_t mainConsoleToken{};
};

class RmlCombatSession final : public pal4::ICombatSystemUiRuntime {
public:
    RmlCombatSession(RmlChapterUi&,RmlCombatPages&,portable::ChapterCombatSystemOwner&,
                     pal4::NativeScriptEventRouter&,RmlCombatSessionServices);
    ~RmlCombatSession() override;
    void PublishStagedPages();
    void RetireStagedPages();
    void Close();
    std::uint32_t ReadWord(std::uint32_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    std::uint8_t ReadByte(std::uint32_t) override;
    void ProcessUiEvent(std::string_view,std::uint32_t,std::uint32_t) override;
    std::uint32_t FindFrame(std::string_view) override;
    std::uint32_t CreateHintWindow(std::uint32_t) override;
    void CleanupHintWindow(std::uint32_t) override;
    std::uint32_t GetConsole() override;
    void UnsubscribeConsoleEvents(std::uint32_t) override;
    std::uint32_t GetActorManager() override;
    void DispatchActorEvent36(std::uint32_t) override;
    void SyncPlayers() override;
    void EndCombat(std::uint32_t) override;
    std::uint32_t DispatchScriptEvent(std::string_view,std::uint32_t) override;
private:
    void SyncActivities();
    bool DispatchKey(std::uint32_t);
    RmlChapterUi& ui_;RmlCombatPages& pages_;portable::ChapterCombatSystemOwner& system_;
    pal4::NativeScriptEventRouter& router_;RmlCombatSessionServices services_;bool closed_{};
};
}
