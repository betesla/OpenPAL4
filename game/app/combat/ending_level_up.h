#pragma once
#include "ending_sequence.h"
#include <functional>
#include <memory>
#include <string_view>
namespace pal4::portable {class CombatStartOwner;class ChapterCombatSystemOwner;class CombatTaskQueue;class SoundServices;struct OriginalDatabaseCatalogs;}

struct ChapterCombatEndingLevelUpActions {
    std::function<void()> cleanup_console;
    std::function<std::uint32_t(std::uint32_t)> create_action;
    std::function<void(std::uint32_t)> cancel_action;
    std::function<std::uint32_t(std::uint32_t,std::string_view,std::string_view)> spawn_effect;
    std::function<void(std::uint32_t)> reset_effect;
};
struct ChapterCombatEndingLevelUpHints {
    std::function<void(std::uint32_t,std::uint32_t)> setFlag;
    std::function<void(std::uint32_t,std::string_view,float,float,float)> show;
};
class ChapterCombatEndingLevelUp final:public IChapterCombatEndingResultServices {
public:
    ChapterCombatEndingLevelUp(ICombatEndingWindowPort&,ChapterCombatEndingLevelUpHints,
        pal4::portable::CombatStartOwner&,pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatTaskQueue&,pal4::portable::SoundServices&,
        const pal4::portable::OriginalDatabaseCatalogs&,ChapterCombatEndingLevelUpActions);
    ~ChapterCombatEndingLevelUp() override;
    void CleanupCombatConsole() override;
    void HandleLevelUp(std::uint32_t row,std::int32_t level,std::uint32_t actor,
                       std::uint32_t hint,std::uint32_t record) override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
