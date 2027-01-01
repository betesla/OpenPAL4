#pragma once
#include "core/mods/recruit_field.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable { struct ChapterHost; }
namespace pal4::mods {
namespace recruitment {
inline thread_local bool (*accepts)(unsigned)=nullptr;
inline thread_local void (*use)(portable::ChapterHost&,unsigned,unsigned)=nullptr;
inline bool available(unsigned id){return accepts && use && accepts(id);}
}
// Immutable rows owned by a private party account; no fifth slot or pointer in DAT.
struct CompanionLevel {
    unsigned xp{};
    std::array<int,7> stats{}; // HP MP ATK DEF SPD LUCK SPIRIT
};
struct Companion {
    std::string id,weapon,weaponName,weaponModel;
    unsigned token{},curve{},powerFrom{},weaponId{},weaponRig{3};
    std::set<unsigned> stunts,scaling;
    int luck{},spirit{},weaponLuck{},weaponSpirit{};
    std::map<unsigned,CompanionLevel> levels;
    unsigned level{1},xp{},rage{},limit{5},slot{4};
    bool leading{};
    bool armed{true};
    unsigned equipmentRole{};
    FieldAbility field;
    std::array<unsigned,5> armor{};
    std::shared_ptr<const CompanionStock> armory;
    std::shared_ptr<const CompanionSheet> sheet;
    std::map<unsigned,CompanionForge> forged; // 1..5; never serialize stock pointers or tokens
    CompanionTraits traits()const{
        auto result=sheet->actor;
        if(armed)result.add(sheet->weapon);
        for(unsigned i=0;i<armor.size();++i)if(armor[i]){
            const auto found=forged.find(i+1);
            result.add(found==forged.end()?armory->at(armor[i]).traits:found->second.traits);
        }
        return result;
    }
    int clothing(unsigned index)const{
        int value=0;
        for(unsigned i=0;i<armor.size();++i)if(armor[i]){
            const auto found=forged.find(i+1);
            value+=(found==forged.end()?armory->at(armor[i]).core:found->second.core).at(index);
        }
        return value;
    }
    int bonus(unsigned col) const {
        if(level<=1 || levels.empty())return 0;
        return levels.at(level).stats.at(col)-levels.at(1).stats.at(col);
    }
    float scale(unsigned skill)const {
        if(!scaling.contains(skill) || level<=powerFrom)return 1.f;
        return 1.f+float(level-powerFrom)/float(99-powerFrom);
    }
    void start(unsigned at) {
        if(levels.size()!=99)throw std::logic_error("missing companion level curve");
        level=std::clamp(at,1u,99u);
        xp=level==1?0:levels.at(level-1).xp;
    }
    void award(unsigned value) {
        if(levels.empty())return;
        xp=unsigned(std::min<std::uint64_t>(2147483647u,std::uint64_t(xp)+value));
        while(level<99 && xp>=levels.at(level).xp)++level;
    }
};
} // namespace pal4::mods
