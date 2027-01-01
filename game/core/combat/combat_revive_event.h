#pragma once
#include "core/mods/rule.h"
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace pal4::portable {
namespace death {
inline constexpr std::string_view api="pal4.rules.death";
struct Plan {
    std::int32_t hpBasis{},consumeSkill{};
};
inline constexpr Plan Original(std::int32_t requested,std::int32_t marker) noexcept {
    return requested==3 && marker==1 ? Plan{10000,7432} : Plan{};
}

// Only one snapshot and one result. Never clear the marker to find out whether
// the guest can run. No new status or HP reads on the legacy fallback path.
template<class ValidSkill>
Plan Decide(std::int32_t requested,std::int32_t marker,std::int32_t health,bool player,
            ValidSkill&& validSkill,bool* accepted=nullptr) {
    if(accepted)*accepted=false;
    const Plan original=Original(requested,marker);
    if(requested!=3)return original;
    double revive=-1,basis=-1,consume=-1;
    if(!mods::rules::decide(api,"deathDecision",
            {{"requested",requested},{"reviveState",marker},{"healthState",health},{"player",player}},
            {{"revive",revive,0,1,true},{"hpBasis",basis,0,10000,true},
             {"consumeSkill",consume,0,2147483647,true}}))
        return original;
    // Coupled validation precedes all changes. In particular, a bad skill
    // must not leave a half-applied policy (or suppress an ordinary death).
    if(revive==0 && basis==0 && consume==0){if(accepted)*accepted=true;return {};}
    if(revive!=1 || marker<=0 || !(basis>=1 && basis<=10000) || std::trunc(basis)!=basis ||
       !(consume>=0 && consume<=2147483647) || std::trunc(consume)!=consume)return original;
    const auto id=static_cast<std::int32_t>(consume);
    if(id && !std::forward<ValidSkill>(validSkill)(id))return original;
    if(accepted)*accepted=true;
    return {static_cast<std::int32_t>(basis),id};
}
} // namespace death

// ActorManager_ProcessPropertyAction4 (0x52ED50). Never retry after a native
// notification: the synchronous observers have already seen the state.
template<class Clear,class MaxHp,class SetHp,class Notify,class Remove,class State>
std::optional<std::int32_t> ApplyReviveOnDeath(death::Plan plan,
        Clear&& clear,MaxHp&& maximum,SetHp&& set,Notify&& notify,Remove&& remove,State&& state) {
    if(!plan.hpBasis)return std::nullopt;
    std::forward<Clear>(clear)();
    // Clearing EAST_F can change the cap. Query it only here, once, as before.
    const auto cap=std::forward<MaxHp>(maximum)();
    auto hp=cap;
    if(cap>0 && plan.hpBasis!=10000) {
        const auto scaled=static_cast<std::int64_t>(cap)*plan.hpBasis/10000;
        hp=static_cast<std::int32_t>(scaled>0?scaled:1);
    }
    std::forward<SetHp>(set)(hp);
    std::forward<Notify>(notify)();
    if(plan.consumeSkill)std::forward<Remove>(remove)(plan.consumeSkill);
    return std::forward<State>(state)();
}
}
