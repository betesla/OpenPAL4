#pragma once

#include "core/characters/player_magic_learning.h"
#include "core/mods/rule.h"
#include <bit>
#include <cmath>

namespace pal4::portable::study {
inline constexpr std::string_view api = "pal4.rules.study";

// These are the actual ROLE_ID and signed level inputs used by the legacy
// conditional status query, not the roster slot or the normalized role index.
struct Student {
    std::int32_t role;
    std::int32_t level;
};

inline std::int32_t Allowance(Student who,std::int32_t original) noexcept {
    if(!mods::rules::bound(api))return original;
    double value=original;
    if(!mods::rules::decide(api,"studyAllowance",{{"role",who.role},{"level",who.level}},
        {{"value",value,0,2147483647.,true}}) ||
       !std::isfinite(value) || value<0 || value>2147483647. || std::trunc(value)!=value)
        return original;
    return static_cast<std::int32_t>(value);
}

// A provider can relax or tighten the tree, never the amount debited. The
// caster path (already mastered) does not request an admission decision.
inline bool Admission(Student who,const MagicDbSkillRecord& record,std::int32_t current,
                      const PlayerMagicPoints& points,bool original) noexcept {
    const auto cost=std::bit_cast<std::int32_t>(record.threshold_3c);
    if(!mods::rules::bound(api) || cost<=0 || points.remaining<cost || current<0 ||
       points.invested<0 || points.available<points.remaining)return original;
    double allow=original?1.:0.;
    if(mods::rules::decide(api,"studyAdmission",{
        {"role",who.role},{"level",who.level},{"magic",record.key},{"element",record.category},
        {"cost",cost},{"minimum",std::bit_cast<std::int32_t>(record.minimum_total_40)},
        {"paid",current},{"available",points.available},{"invested",points.invested},{"remaining",points.remaining}},
        {{"allowed",allow,0,1,true}}) && (allow==0 || allow==1))
        return allow==1;
    return original;
}
} // namespace pal4::portable::study
