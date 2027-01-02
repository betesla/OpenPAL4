#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <string_view>

namespace pal4::portable {struct ChapterHost;}
namespace pal4::sdl_game {struct CombatInputObservation;}

namespace pal4::switch_game::bench {
// Literal shipped PALWorld/CombatWorld CPK stems. Never interpret a path,
// user-supplied program, monster list or script declaration.
inline constexpr std::array<std::string_view,39> battleAreas{
    "M01","M02A","M02C","M03A","M03B","M03C","M04","M05","M06",
    "M07A","M07B","M07C","M07D","M08","M09A","M09B","M09C","M10A","M10C",
    "M11","M12","M13A","M13B","M14","M15A","M15B","M15C","M16",
    "M17A","M17B","M17C","M17D","M18","M19A","M19B","M19C","M20A","M20B","Q02"
};

constexpr std::string_view CanonicalBattleArea(std::string_view input) noexcept {
    if(input.size()!=3 && input.size()!=4)return {};
    char name[4]{};
    for(std::size_t i=0;i<input.size();++i){
        const char c=input[i];
        name[i]=c>='a' && c<='z'?static_cast<char>(c-'a'+'A'):c;
    }
    for(auto area:battleAreas)if(area==std::string_view(name,input.size()))return area;
    return {};
}

namespace battle_detail {
// M01's captured initial encounter (combat_start_owner_tests.cpp): both
// entries have position 1. We request these actors, not a replayed image.
inline constexpr std::int32_t monster=2501;
inline constexpr std::int32_t position=1;

template<class Observation>
bool CommandReady(const Observation& view) noexcept {
    if(!view.available || view.system_phase!=4 || !view.control_started || !view.control_actor)
        return false;
    bool player=false;
    std::uint32_t firstMonster{};
    unsigned monsters{};
    for(const auto& actor:view.actors){
        const bool visible=actor.actor && actor.hp>0 && !actor.animation.empty();
        if(actor.player){
            if(visible && actor.actor==view.control_actor)player=true;
        }else{
            if(!visible || actor.record_id!=monster || actor.actor==firstMonster ||
               actor.actor==view.control_actor)return false;
            firstMonster=actor.actor;
            ++monsters;
        }
    }
    return player && monsters==2;
}
}

class BattleTrial final {
public:
    // Before update: enter once, or monitor the same live battle.
    void Step(portable::ChapterHost&,std::string_view battle);
    // After presentation, only while WaitingForActors(). No actor snapshots
    // or borrowed world resources are kept during the timed samples.
    void Observe(portable::ChapterHost&,const sdl_game::CombatInputObservation&);
    bool WaitingForActors() const noexcept {return stage_==Stage::starting;}
    bool Ready() const noexcept {return stage_==Stage::ready;}
private:
    enum class Stage { field,starting,ready };
    Stage stage_{Stage::field};
    std::string_view area_;
    std::chrono::steady_clock::time_point deadline_{};
};

}
