#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace pal4::mods {
// Value copies only. Equipment quantities are signed deltas encoded as original u32 words.
struct CompanionTraits {
    int gain{};
    std::array<unsigned,5> elements{};
    std::array<unsigned,6> attack{};
    std::array<float,4> rates{};
    std::array<float,6> react{},extract{};
    template<class Stats> static CompanionTraits copy(const Stats& s){
        return {std::bit_cast<int>(s.core[1]),s.elements,s.attack,s.rates,s.react,s.extract};
    }
    template<class Stats> void apply(Stats& s)const{
        s.core[1]=std::bit_cast<unsigned>(gain);s.elements=elements;s.attack=attack;
        s.rates=rates;s.react=react;s.extract=extract;
    }
    bool valid()const{
        const auto finite=[](auto a){for(auto v:a)if(!std::isfinite(v) || std::abs(v)>100.f)return false;return true;};
        for(auto v:attack)if(std::abs(double(std::bit_cast<int>(v)))>100000.)return false;
        for(auto v:elements)if(std::abs(double(std::bit_cast<int>(v)))>100000.)return false;
        return gain>=-100000 && gain<=100000 && finite(rates) && finite(react) && finite(extract);
    }
    void add(const CompanionTraits& other){
        auto sum=[](auto& a,const auto& b){for(unsigned i=0;i<a.size();++i)a[i]+=b[i];};
        gain+=other.gain;
        sum(elements,other.elements);sum(attack,other.attack);sum(rates,other.rates);
        sum(react,other.react);sum(extract,other.extract);
    }
    template<class Stats,class Words> void project(Stats& stats,Words& words)const{
        apply(stats);
        auto put=[&](unsigned at,const auto& values){for(auto v:values)words[at++]=std::bit_cast<unsigned>(v);};
        put(9,rates);put(13,attack);put(19,react);put(25,extract);put(31,elements);
    }
};
struct CompanionSheet {
    struct Art {unsigned id{},skill{},cost{};std::string name,target;};
    CompanionTraits actor,weapon;
    std::vector<Art> arts;
};
struct CompanionForge {
    unsigned definition{},potential{};
    std::array<int,8> core{};
    CompanionTraits traits;
    bool valid()const{
        for(int v:core)if(v < -100000 || v>100000)return false;
        return potential<=100000 && traits.gain==core[1] && traits.valid();
    }
};
}
