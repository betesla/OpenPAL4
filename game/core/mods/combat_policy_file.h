#pragma once
#include "core/mods/combat_policy.h"
#include <nlohmann/json.hpp>
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>
namespace pal4::mods::combatPolicy {
using Doc=nlohmann::json;
inline void check(bool value,const char* why){if(!value)throw std::invalid_argument(why);}
inline void fields(const Doc& node,std::initializer_list<std::string_view> known){
    check(node.is_object(),"expected combat policy object");
    for(auto& [key,value]:node.items())
        check(std::find(known.begin(),known.end(),key)!=known.end(),"unknown combat policy field");
}
inline std::uint32_t integer(const Doc& n,std::uint32_t lo,std::uint32_t hi){
    check(n.is_number_integer() && n>=lo && n<=hi,"combat policy integer out of range");
    return n.get<std::uint32_t>();
}
inline auto version(std::string_view text){
    std::array<std::uint32_t,3> parts{};
    for(unsigned i=0;i<3;++i){
        auto sep=text.find('.');
        check((i==2)==(sep==text.npos),"expected release triple");
        auto t=text.substr(0,sep);
        check(!t.empty() && (t.size()==1 || t.front()!='0'),"invalid version component");
        auto [ptr,err]=std::from_chars(t.data(),t.data()+t.size(),parts[i]);
        check(err==std::errc{} && ptr==t.data()+t.size(),"invalid release");
        if(i<2)text.remove_prefix(sep+1);
    }
    return parts;
}
// One matching parent is required, independently of optional dependency UX.
struct Builder {
    Policy policy;
    unsigned count{};
    void add(const Doc& lock,const std::string& owner,const Doc& doc){
        check(++count<=16 && lock.contains("saveBranch"),"combat policy requires a private branch");
        fields(doc,{"schema","parents","fullPrizePool","clearPreview","snapshotEvents","defendSkill","retainTurnProperty","gameForgeRandom","groupItemFilter","casterMagicBonus","delayedGuard","redirectFunction","blockFunction"});
        integer(doc.at("schema"),1,1);
        const auto& parents=doc.at("parents");
        const auto& activePackages=lock.at("packages");
        check(parents.is_object() && !parents.empty() && parents.size()<=128,"invalid parent profiles");
        std::string selected;
        for(auto& [id,v]:parents.items()){
            check(!id.empty() && id.size()<=96,"invalid parent id");
            if (id==owner) {
                // An integrated policy belongs to the actual active database,
                // not an arbitrary add-on naming itself as a parent.
                const auto& resources=lock.at("resources");
                bool ownsData=false;
                for (const auto& [path,provider]:resources.items()){
                    if (path.starts_with("rules/database/") && provider==owner) {
                        ownsData=true;
                        break;
                    }
                }
                check(parents.size()==1 && ownsData,"local policy requires an active database");
            }
            auto required=version(v.get<std::string>());
            if(!activePackages.contains(id))continue;
            check(selected.empty(),"multiple matching gameplay parents");
            check(version(activePackages.at(id).at("version").get<std::string>())>=required,"parent release too old");
            selected=id;
        }
        check(!selected.empty(),"enable a supported gameplay parent first");
        auto enable=[&](const char* key,bool& flag){
            if(!doc.contains(key))return;
            check(doc.at(key)==true && !flag,"invalid or duplicate combat flag");
            flag=true;
        };
        auto bind=[&](const char* key,std::uint32_t& function){
            if(!doc.contains(key))return;
            check(!function,"duplicate guard function");
            function=integer(doc.at(key),1,2147483647u);
        };
        enable("retainTurnProperty",policy.retainTurnProperty);
        enable("gameForgeRandom",policy.gameForgeRandom);
        enable("groupItemFilter",policy.groupItemFilter);
        enable("casterMagicBonus",policy.casterMagicBonus);
        enable("delayedGuard",policy.delayedGuard);
        bind("redirectFunction",policy.redirectFunction);
        bind("blockFunction",policy.blockFunction);
        if(doc.contains("fullPrizePool")){
            check(doc.at("fullPrizePool")==true && !policy.fullPool,"invalid or duplicate prize policy");
            policy.fullPool=true;
        }
        if(doc.contains("defendSkill")){
            check(!policy.defendSkill,"conflicting defend skill policies");
            policy.defendSkill=integer(doc.at("defendSkill"),1,2147483647u);
        }
        if(doc.contains("snapshotEvents")){
            const auto& events=doc.at("snapshotEvents");
            check(events.is_array() && !events.empty() && events.size()<=16,"invalid skill event list");
            // One file may not repeat a key. Across files identical requests
            // are idempotent: participants see the same immutable event batch.
            std::set<std::uint32_t> unique;
            for(auto& e:events)check(unique.insert(integer(e,1,255)).second,"duplicate skill snapshot event");
            policy.snapshotEvents.insert(unique.begin(),unique.end());
        }
        if(doc.contains("clearPreview")){
            const auto& preview=doc.at("clearPreview");
            fields(preview,{"only","range","records"});
            bool apply=true;
            if(preview.contains("only")){
                auto& ids=preview.at("only");
                check(ids.is_array() && !ids.empty() && ids.size()<=parents.size(),"invalid preview profiles");
                std::set<std::string> unique;
                for(auto& item:ids){
                    auto id=item.get<std::string>();
                    check(parents.contains(id) && unique.insert(id).second,"unknown or duplicate preview profile");
                }
                apply=unique.contains(selected);
            }
            auto& range=preview.at("range");
            check(range.is_array() && range.size()==2,"expected preview range");
            auto lo=integer(range[0],1,0xffffffffu),hi=integer(range[1],lo,0xffffffffu);
            auto& rules=preview.at("records");
            check(rules.is_array() && !rules.empty() && rules.size()<=128,"invalid preview filters");
            for(auto& words:rules){
                check(words.is_array() && words.size()<=17,"invalid skill prefix");
                Rule rule{{},lo,hi};
                for(auto& w:words)rule.prefix.push_back(integer(w,0,0xffffffffu));
                if(!apply)continue;
                for(auto& r:policy.clear){
                    auto n=std::min(r.prefix.size(),rule.prefix.size());
                    if(r.minimum<=hi && lo<=r.maximum && std::equal(r.prefix.begin(),r.prefix.begin()+n,rule.prefix.begin()))
                        throw std::invalid_argument("overlapping preview policies");
                }
                check(policy.clear.size()<256,"preview policy budget");
                policy.clear.push_back(std::move(rule));
            }
        }
        check(doc.size()>2,"empty combat policy");
    }
};
}
