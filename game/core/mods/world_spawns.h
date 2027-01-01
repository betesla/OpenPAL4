#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods {
struct WorldSpawnRule {
    struct Condition {int global,low,high;};
    std::string id,world,scene,source;
    std::array<float,3> position{};
    int low{},high{};
    std::int64_t delay{};
    std::vector<Condition> when;
    bool allows(const std::array<std::int32_t,48>& flags)const{
        if(flags[0]<low || flags[0]>high)return false;
        for(const auto& c:when)
            if(flags.at(c.global)<c.low || flags.at(c.global)>c.high)return false;
        return true;
    }
};
inline std::vector<WorldSpawnRule> ParseWorldSpawns(std::string_view text){
    using Document=nlohmann::json;
    auto check=[](bool ok,const char* why){if(!ok)throw std::invalid_argument(why);};
    auto number=[&](const Document& n,std::int64_t lo,std::int64_t hi){
        check(n.is_number_integer() && (!n.is_number_unsigned() || n.get<std::uint64_t>()<=std::uint64_t(hi)),
              "spawn integer expected");
        auto value=n.get<std::int64_t>();
        check(value>=lo && value<=hi,"spawn out of range");
        return value;
    };
    auto fields=[&](const Document& doc,std::initializer_list<std::string_view> names){
        check(doc.is_object(),"spawn object expected");
        for(const auto& [k,v]:doc.items())
            check(std::find(names.begin(),names.end(),k)!=names.end(),"unknown spawn field");
    };
    check(text.size()<=256*1024,"world rules exceed 256 KiB");
    const auto doc=Document::parse(text);
    fields(doc,{"schema","spawns"});
    number(doc.at("schema"),1,1);
    const auto& spawns=doc.at("spawns");
    check(spawns.is_array() && !spawns.empty() && spawns.size()<=128,"invalid world rules");
    std::vector<WorldSpawnRule> out;
    std::set<std::string> ids;
    for(const auto& item:spawns){
        fields(item,{"id","world","scene","template","position","storyMin","storyMax","respawnMs","when"});
        WorldSpawnRule r;
        r.id=item.at("id").get<std::string>();r.world=item.at("world").get<std::string>();
        r.scene=item.at("scene").get<std::string>();r.source=item.at("template").get<std::string>();
        auto valid=[](const std::string& s){return !s.empty() && s.size()<=64 &&
            s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==s.npos;};
        check(valid(r.id)&&valid(r.world)&&valid(r.scene)&&valid(r.source)&&ids.insert(r.id).second,"invalid spawn identity");
        const auto& pos=item.at("position");
        check(pos.is_array() && pos.size()==3,"spawn xyz expected");
        for(int i=0;i<3;++i){
            r.position[i]=pos.at(i).get<float>();
            check(std::isfinite(r.position[i]) && std::abs(r.position[i])<=1000000.f,"invalid spawn coordinate");
        }
        r.low=item.contains("storyMin")?int(number(item.at("storyMin"),0,INT32_MAX)):0;
        r.high=item.contains("storyMax")?int(number(item.at("storyMax"),r.low,INT32_MAX)):INT32_MAX;
        r.delay=number(item.at("respawnMs"),1000,30LL*24*60*60*1000);
        if(item.contains("when")){
            const auto& tests=item.at("when");
            check(tests.is_array() && tests.size()<=16,"spawn condition budget");
            std::set<int> vars;
            for(const auto& test:tests){
                fields(test,{"global","min","max"});
                const int g=int(number(test.at("global"),0,47));
                check(vars.insert(g).second,"duplicate spawn variable");
                int lo=int(number(test.at("min"),INT32_MIN,INT32_MAX));
                r.when.push_back({g,lo,int(number(test.at("max"),lo,INT32_MAX))});
            }
        }
        out.push_back(std::move(r));
    }
    return out;
}
} // namespace pal4::mods
