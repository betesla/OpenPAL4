#pragma once
#include "core/mods/battle_port.h"
#include "core/combat/combat_view_action.h"
#include <functional>
namespace pal4::portable { class ChapterCombatBattleSession; class ChapterCombatBattleFlow; }

namespace pal4::mods {
// Observer owns no combat state and is never assigned to battlePort. Its only
// use of the live-battle's replacement slot is scoped teardown on Close().
struct ViewBattleFrame : portable::CombatFocusFrame {};
struct ViewBattleReader : BattlePort {
    portable::ChapterCombatBattleSession* battle{};
    portable::ChapterCombatBattleFlow* flow{};
    std::function<std::uint32_t()> control;
    virtual ViewBattleFrame read() const=0;
    bool advance(CombatSystemFrameState&,float) override{return false;}
    bool visible() const noexcept override{return false;}
    void input(BattleInput) noexcept override{}
    const std::vector<BattleLabel>& labels() const noexcept override{return empty;}
private:
    std::vector<BattleLabel> empty;
};
inline thread_local bool requestBattleView{};
inline thread_local ViewBattleReader* battleViewReader{};
}
