#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <vector>
namespace pal4::mods::combatPolicy {
// Owned data only: no VM, pointers to a DB, or callbacks survive activation.
struct Rule {
    std::vector<std::uint32_t> prefix;
    std::uint32_t minimum{},maximum{};
};
struct Policy {
    bool fullPool{};
    bool retainTurnProperty{},gameForgeRandom{},groupItemFilter{},casterMagicBonus{},delayedGuard{};
    std::uint32_t redirectFunction{},blockFunction{};
    std::set<std::uint32_t> snapshotEvents;
    std::vector<Rule> clear;
    std::uint32_t defendSkill{};
    template<class Read> bool clearPreview(std::uint32_t status,Read word) const {
        if(!status)return false;
        for(auto& rule:clear){
            if(status<rule.minimum || status>rule.maximum)continue;
            unsigned i=0;
            for(;i<rule.prefix.size();++i)if(word(i)!=rule.prefix[i])break;
            if(i==rule.prefix.size())return true;
        }
        return false;
    }
};
// One activation per game thread, initialized only on first use. A namespace
// inline thread_local object with a non-trivial destructor can emit conflicting
// TLS initialization thunks when linked across standalone MinGW consumers.
inline Policy& current() {
    static thread_local Policy policy;
    return policy;
}
}
