#pragma once

#include "core/combat/combat_skill_quote.h"
#include "core/combat/original_combat_data.h"
#include "core/mods/rule.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <variant>

namespace pal4::portable::magic_rules {
inline constexpr std::string_view api="pal4.rules.magic";

// Only complete, non-sentinel Magic rows enter this contract. The script
// owns the gate and debit. The engine owns availability, identity and funds.
inline CombatSkillQuote Evaluate(std::uint32_t role,std::uint32_t magic,std::uint32_t element,
        bool learned,bool forbidden,bool repeat,std::int32_t mp,std::int32_t cost) noexcept {
    const CombatSkillQuote native{cost,(repeat || (learned && !forbidden)) && cost<=mp};
    if(cost<0)return native;
    double allowed=native.allowed,delta=-double(cost);
    if(!mods::rules::decide(api,"magicQuote",{
        {"role",role},{"magic",magic},{"element",element},{"learned",learned},
        {"forbidden",forbidden},{"repeat",repeat},{"mp",mp},{"cost",cost}},
        {{"allowed",allowed,0,1,true},{"mpDelta",delta,-2147483647,0,true}}))return native;
    if((allowed!=0 && allowed!=1) || !std::isfinite(delta) || delta>0 ||
       delta< -2147483647. || std::trunc(delta)!=delta)return native;
    const auto price=static_cast<std::int32_t>(-delta);
    return {price,allowed!=0 && price<=mp};
}

template<class Player>
inline std::optional<CombatSkillQuote> Offer(const OriginalCombatRecord& row,std::uint32_t id,
        const Player& actor,bool repeat=false,bool sorted=false) {
    if(!mods::rules::bound(api))return {};
    const auto number=[&](const char* name)->const std::uint32_t*{
        auto it=row.fields.find(name);
        return it==row.fields.end()?nullptr:std::get_if<std::uint32_t>(&it->second);
    };
    const auto* cost=number("CONSUMED_MP");
    const auto* element=number("FELEMENTS");
    const auto& c=actor.Collections();
    if(!cost || *cost>INT32_MAX || !element || *element>=c.indexed.size())return {};
    const auto& learned=c.indexed[*element];
    const auto& blocked=c.forbidden;
    const bool known=sorted?std::binary_search(learned.begin(),learned.end(),id):
        std::find(learned.begin(),learned.end(),id)!=learned.end();
    const bool denied=std::find(blocked.begin(),blocked.end(),std::bit_cast<std::int32_t>(id))!=blocked.end();
    return Evaluate(actor.RoleId(),id,*element,known,denied,repeat,actor.CurrentStat(9u),static_cast<std::int32_t>(*cost));
}

// A private row is needed only on repricing. The native record image, the
// regular child and the quick effect must all see that same immutable row.
inline std::unique_ptr<OriginalCombatRecord> Reprice(const OriginalCombatRecord& row,
                                                     const CombatSkillQuote& offer) {
    if(!offer.allowed || offer.cost<0)throw std::invalid_argument("unavailable player Magic");
    if(std::get<std::uint32_t>(row.fields.at("CONSUMED_MP"))==std::uint32_t(offer.cost))return {};
    auto copy=std::make_unique<OriginalCombatRecord>(row);
    copy->fields.at("CONSUMED_MP")=static_cast<std::uint32_t>(offer.cost);
    return copy;
}
} // namespace pal4::portable::magic_rules
