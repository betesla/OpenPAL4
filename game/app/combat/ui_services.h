#pragma once

#include "scene_platform.h"
#include <array>
#include <memory>
#include <string_view>
#include <cstdint>

class ChapterCombatHints;
class ChapterCombatUi;
class ChapterUiFrameManager;
namespace pal4 {
class ICombatSystemStartConsoleRuntime;
class ICombatSystemUiRuntime;
}
namespace pal4::portable {
class CombatStartOwner;
class PlayerRoster;
class PlayerEquipment;
class CombatSkillSystemOwner;
}
namespace pal4::sdl_game {
class ChapterCombatScenePlatform;
class Ui;

class ChapterCombatUiFrameManager final : public ICombatUiFrameManager {
public:
    explicit ChapterCombatUiFrameManager(::ChapterUiFrameManager& manager):manager_(manager){}
    void EnableFrameManager() override;
    ::ChapterUiFrameManager& Manager() const noexcept {return manager_;}
private:
    ::ChapterUiFrameManager& manager_;
};

class IChapterCombatUiServices {
public:
    virtual ~IChapterCombatUiServices()=default;
    virtual bool Uses(const ICombatSystemUiRuntime&,const ICombatUiFrameManager&) const noexcept=0;
    // The SDL Ending bridge still requires the legacy frame manager.
    virtual ::ChapterUiFrameManager* LegacyFrameManager() noexcept {return nullptr;}
    virtual void BindInput()=0;
    virtual void UnbindInput()=0;
    virtual void BindConsole(ICombatSystemStartConsoleRuntime&)=0;
    virtual void UnbindConsole() noexcept=0;
    virtual void BindHints()=0;
    virtual void UnbindHints() noexcept=0;
    // Legacy hints remain borrowed until the portable hint presentation is available.
    virtual ::ChapterCombatHints* Hints() noexcept=0;
    virtual std::uint32_t EnsureHint(std::uint32_t variant)=0;
    virtual void CleanupHint(std::uint32_t)=0;
    virtual void ShowHint(std::uint32_t,std::u32string_view,float,float,float,std::uint8_t)=0;
    virtual void BindPlayerWriteback(portable::CombatStartOwner&,portable::PlayerRoster&,
                                     portable::PlayerEquipment&,portable::CombatSkillSystemOwner&)=0;
    virtual void UnbindPlayerWriteback() noexcept=0;
    virtual void ClosePages()=0;
    // Main, Action, Role and Ending in this order.
    virtual std::array<bool,4> PageVisibility() const=0;
};

std::unique_ptr<IChapterCombatUiServices> CreateSdlCombatUiServices(
    Ui&,::ChapterCombatUi&,ChapterCombatUiFrameManager&,ChapterCombatScenePlatform&);
}
