#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::interaction {
struct Anchor {
    std::string world,area,npc,entry;
    unsigned slot{};
    std::array<float,3> point{};
    float radius{},angle{};
};
struct Rules {
    bool refillFirst{},rotate{},order{},carry{},standIns{};
    bool projectVitals{};
    unsigned storyLeader{},rank{};
    std::set<std::string> worlds,phases;
    std::map<std::string,std::vector<std::string>> stories;
    std::vector<Anchor> anchors;
    std::string command,prompt,leaderButton,binding;
    bool accepts(std::string_view world)const{
        for(const auto& item:worlds){
            if(item.size()!=world.size())continue;
            bool same=true;
            for(std::size_t i=0;i<item.size();i++){
                const auto c=world[i];
                if(item[i]!=(c>='a'&&c<='z'?char(c-32):c)){same=false;break;}
            }
            if(same)return true;
        }
        return false;
    }
};
inline thread_local const Rules* current{};
// Installed by the signed host before cold load (the HUD is built afterwards).
struct VitalOwner {std::string package,signer;};
inline thread_local VitalOwner (*vitalOwner)(){};
// Rules live at the same address after a reload. Do not let the next policy
// inherit another generation's in-progress leader switch.
inline thread_local std::uint64_t revision{};
struct LeaderReturn {
    std::uint64_t context{},generation{};
    unsigned original{},temporary{};
    bool valid(const Rules* policy,std::uint64_t epoch,std::string_view destination)const{
        return context && policy && generation==epoch && policy->storyLeader==temporary &&
               original!=temporary && original<4 && policy->accepts(destination);
    }
    bool survives(const Rules* policy,std::uint64_t epoch,std::string_view destination,
                  bool loadingSave,bool ownerActive)const{
        return !loadingSave && ownerActive && valid(policy,epoch,destination) && policy->carry;
    }
    bool mayRestore(const Rules* policy,std::uint64_t epoch,std::string_view destination,
                    unsigned leader,bool stillMember)const{
        return stillMember && leader==temporary && valid(policy,epoch,destination);
    }
};
inline thread_local bool choosingLeader{};
struct ChoiceScope {
    bool prior=choosingLeader;
    explicit ChoiceScope(bool enabled){choosingLeader=enabled;}
    ~ChoiceScope(){choosingLeader=prior;}
};
inline bool allow(std::string_view world,bool Rules::*option){
    return current && current->*option && current->accepts(world);
}
struct Rest {
    bool consumed{};
    template<class Refill>void begin(bool early,Refill refill){
        consumed=false;
        if(early){refill();consumed=true;}
    }
    template<class Refill>void finish(Refill refill){
        if(!consumed)refill();
        consumed=true;
    }
};
struct Situation {
    unsigned phase{};
    bool selector{},target{},result{},blocked{};
    bool allowed(const Rules& rules)const{
        if(blocked || selector || target || result || !phase || phase>5)return false;
        const auto category=phase<=1?"opening":phase==4?"commands":"acting";
        return rules.phases.contains(category);
    }
};
// One live native encounter owns both dispatch and the optional score override.
// No service or command stores a game address in a manifest or guest value.
struct Fight {
    static inline thread_local Fight* active{};
    const void* stats{};
    std::function<void()> victory;
    std::function<unsigned()> phase;
    std::optional<unsigned> forced;
    std::optional<unsigned> pending;
    std::uint64_t serial{};
    static inline thread_local std::uint64_t next{};
    void bind(const void* scores,std::function<void()> fn,std::function<unsigned()> stage){
        if(active)throw std::logic_error("another combat owns interaction dispatch");
        stats=scores;victory=std::move(fn);phase=std::move(stage);serial=++next;active=this;
    }
    void close(){pending.reset();victory={};phase={};}
    ~Fight(){if(active==this)active=nullptr;}
    bool request(unsigned rank){
        if(!victory || forced || pending || rank>4 || phase()>5)return false;
        pending=rank;return true;
    }
    void pump(){
        if(!pending || !victory)return;
        const auto state=phase();
        if(state<2)return; // wait for the native quick-end registration window
        if(state>5){pending.reset();return;}
        forced=pending;pending.reset();
        auto invoke=std::move(victory);
        try{invoke();}catch(...){forced.reset();throw;}
    }
    static std::optional<unsigned> grade(const void* owner){
        if(active && active->stats==owner)return active->forced;
        return {};
    }
};
}
