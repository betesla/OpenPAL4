#pragma once

#include "core/combat/original_combat_data.h"
#include "core/mods/rule.h"
#include <cmath>
#include <memory>
#include <variant>

namespace pal4::portable::stunt_rules {
inline constexpr std::string_view api="pal4.rules.stunt";

struct Prerequisites {
    bool allowed;
    bool check_skill;
    bool check_property;
};

// The signed provider can waive a prerequisite, not choose an unrelated
// skill/property ID, invent a new target kind or write the player's skill set.
inline Prerequisites Access(std::uint32_t stunt,bool learned,bool forbidden,
                            std::uint32_t skill,std::uint32_t property) noexcept {
    const Prerequisites native{learned && !forbidden,skill!=0,property!=0};
    double allow=native.allowed,need_skill=native.check_skill,need_prop=native.check_property;
    if(!mods::rules::decide(api,"stuntAccess",
            {{"stunt",stunt},{"learned",learned},{"forbidden",forbidden},{"skill",skill},{"property",property}},
            {{"allowed",allow,0,1,true},{"needSkill",need_skill,0,1,true},{"needProp",need_prop,0,1,true}}))
        return native;
    if((allow!=0 && allow!=1) || (need_skill!=0 && need_skill!=1) || (need_prop!=0 && need_prop!=1) ||
       (need_skill && !skill) || (need_prop && !property))return native;
    return {allow!=0,need_skill!=0,need_prop!=0};
}

// Only project complete numeric rows. With no provider leave even unusual
// records to the original short-circuit order and record accessor.
inline Prerequisites Gate(const OriginalCombatRecord& row,std::uint32_t id,bool learned,bool forbidden) noexcept {
    const Prerequisites native{learned && !forbidden,true,true};
    if(!mods::rules::bound(api))return native;
    auto skill=row.fields.find("SKILL_DEPENDED"),prop=row.fields.find("NEED_PROP_ID");
    if(skill==row.fields.end() || prop==row.fields.end())return native;
    auto s=std::get_if<std::uint32_t>(&skill->second),p=std::get_if<std::uint32_t>(&prop->second);
    return s && p ? Access(id,learned,forbidden,*s,*p) : native;
}

// Use the real table row as the fallback. Do not modify tables or the lifetime
// of a DB reference. A changed quote is held by the parent action until both
// its embedded impact and presentation are done, including in quick mode.
inline std::unique_ptr<OriginalCombatRecord> Quote(const OriginalCombatRecord& row,
                                                   std::uint32_t stunt) {
    if(!mods::rules::bound(api))return {};
    constexpr const char* items[]{"SCP_ID_1","SCP_ID_2","SCP_ID_3","SCP_ID_4","SCP_ID_5"};
    constexpr const char* fields[]{"CONSUMED_RAGE","CONSUMED_MONEY","SCP_ID_1_NUMBER",
        "SCP_ID_2_NUMBER","SCP_ID_3_NUMBER","SCP_ID_4_NUMBER","SCP_ID_5_NUMBER"};
    // Damaged, partial or signed-sentinel rows retain their historical
    // handling, including the differences between AI and manual selection.
    auto number=[&](const char* name) -> std::uint32_t {
        auto it=row.fields.find(name);
        if(it!=row.fields.end())if(const auto* n=std::get_if<std::uint32_t>(&it->second))return *n;
        return UINT32_MAX;
    };
    std::uint32_t ids[5]{},cost[7]{};
    for(unsigned i=0;i<5;++i)if((ids[i]=number(items[i]))>INT32_MAX)return {};
    for(unsigned i=0;i<7;++i)if((cost[i]=number(fields[i]))>INT32_MAX)return {};
    double delta[7]{};
    for(unsigned i=0;i<7;++i)if(i<2 || ids[i-2])delta[i]=-double(cost[i]);
    if(!mods::rules::decide(api,"stuntCharges",
          {{"stunt",stunt},{"rage",cost[0]},{"money",cost[1]},
           {"item0",ids[0]},{"count0",cost[2]},{"item1",ids[1]},{"count1",cost[3]},
           {"item2",ids[2]},{"count2",cost[4]},{"item3",ids[3]},{"count3",cost[5]},
           {"item4",ids[4]},{"count4",cost[6]}},
          {{"rageDelta",delta[0],-2147483647,0,true},{"moneyDelta",delta[1],-2147483647,0,true},
           {"d0",delta[2],-2147483647,0,true},{"d1",delta[3],-2147483647,0,true},
           {"d2",delta[4],-2147483647,0,true},{"d3",delta[5],-2147483647,0,true},
           {"d4",delta[6],-2147483647,0,true}}))return {};
    std::uint32_t proposed[7]{};
    bool changed=false;
    for(unsigned i=0;i<7;++i){
        const double n=-delta[i];
        if(!std::isfinite(n) || n<0 || n>INT32_MAX || std::trunc(n)!=n)return {};
        if(i>=2 && !ids[i-2]){
            if(n!=0)return {};
            proposed[i]=cost[i]; // unused column, retain exact bytes
        }else proposed[i]=static_cast<std::uint32_t>(n);
        if(proposed[i]!=cost[i])changed=true;
    }
    if(!changed)return {};
    // Legacy checks compare slots independently. Don't let an override raise
    // a repeated charge above the amount checked for that same item.
    for(unsigned i=0;i<5;++i)if(ids[i])
        for(unsigned j=0;j<i;++j)if(ids[i]==ids[j] &&
            (proposed[i+2]!=cost[i+2] || proposed[j+2]!=cost[j+2]))return {};
    auto result=std::make_unique<OriginalCombatRecord>(row);
    for(unsigned i=0;i<7;++i)result->fields.at(fields[i])=proposed[i];
    return result;
}
} // namespace pal4::portable::stunt_rules
