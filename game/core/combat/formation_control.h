#pragma once
#include "formation_pose.h"
#include "../mods/mods.h"
#include "../mods/formation_contract.h"
#include <cmath>
#include <optional>
#include <set>

namespace pal4::mods::formation {
inline constexpr auto resource="combat/formation-control";
inline constexpr auto lineupResource="combat/formation";
inline void expect(bool ok,const char* why){if(!ok)throw std::invalid_argument(why);}
inline void fields(const Json& doc,std::initializer_list<std::string_view> names){
    expect(doc.is_object(),"expected lineup object");
    for(const auto& [k,_]:doc.items())
        expect(std::find(names.begin(),names.end(),k)!=names.end(),"unexpected lineup field");
}
inline std::string text(const Json& value,std::size_t max){
    const auto s=value.get<std::string>();
    expect(!s.empty() && s.size()<=max && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;}),
           "invalid lineup text");
    return s;
}
struct Mode {
    unsigned seats{};
    std::optional<portable::formation_detail::Positions> layout;
};
struct Policy {
    std::array<Mode,2> modes;
    std::string key,button,title;
    bool initial{},fieldButton{};
};
inline Policy parse(const Json& doc,const portable::CombatLineup& base,const Json& settings){
    fields(doc,{"format","title","keyboard","gamepad","setting","modes","fieldButton"});
    expect(doc.at("format").is_number_integer() && doc.at("format")==1,"invalid formation control format");
    expect(!base.Temporary() && base.guests.empty(),"lineup control requires an authoritative original party");
    Policy policy;
    policy.title=text(doc.at("title"),24);
    policy.key=text(doc.at("keyboard"),8);
    policy.button=text(doc.at("gamepad"),12);
    policy.initial=settings.at(text(doc.at("setting"),80)).get<bool>();
    policy.fieldButton=doc.value("fieldButton",true);
    bool known=false;
    for(int i=1;i<=12;i++)if(policy.key=="F"+std::to_string(i))known=true;
    expect(known && (policy.button=="Pad.Y" || policy.button=="Pad.X" ||
           policy.button=="Pad.LB" || policy.button=="Pad.RB"),"unsupported lineup input");
    const auto& modes=doc.at("modes");
    expect(modes.is_array() && modes.size()==2,"expected disabled/enabled lineup");
    for(unsigned i=0;i<2;i++){
        const auto& row=modes[i];
        fields(row,{"limit","positions"});
        auto& mode=policy.modes[i];
        const auto& limit=row.at("limit");
        expect(limit.is_number_integer() && limit>=1 && limit<=4,"lineup seat count outside original party");
        mode.seats=limit.get<unsigned>();
        if(!row.contains("positions"))continue;
        const auto& positions=row.at("positions");
        expect(positions.is_array() && positions.size()==mode.seats,"one pair required per seat");
        auto table=portable::kCombatPlayerFormation;
        for(unsigned n=0;n<mode.seats;n++){
            const auto& xy=positions[n];
            expect(xy.is_array() && xy.size()==2,"expected [x,z]");
            for(const auto& v:xy)expect(v.is_number_integer() && v>=-384 && v<=384,"invalid formation coordinate");
            table[n]={xy[0].get<float>(),0,xy[1].get<float>()};
            expect(table[n][2]>=72,"formation crosses combat center");
            for(unsigned prior=0;prior<n;prior++){
                const auto dx=table[n][0]-table[prior][0],dz=table[n][2]-table[prior][2];
                expect(dx*dx+dz*dz>=32*32,"overlapping formation seats");
            }
        }
        mode.layout=table;
    }
    expect(policy.modes[0].seats<policy.modes[1].seats && policy.modes[1].seats==base.limit,
           "lineup modes must increase to signed formation limit");
    return policy;
}
// A choice made during a fight affects only the next encounter. Pointer and
// pad require an armed queue page. A held press never survives a page change.
enum class Page {inactive,field,queue,battle};
enum class Input {keyboard,pad,pointer};
struct Selector {
    bool selected{},applied{};
    Page page=Page::inactive;
    bool focused{true},armed{};
    explicit Selector(bool initial):selected(initial),applied(initial){}
    void enter(Page next){
        if(page!=next)armed=false;
        page=next;
        if(next==Page::field || next==Page::queue)applied=selected;
    }
    void focus(bool value){focused=value;armed=false;}
    void observeNeutral(bool neutral){if(neutral && page==Page::queue && focused)armed=true;}
    bool toggle(Input input){
        if(!focused || page==Page::inactive || (input!=Input::keyboard && (page!=Page::queue || !armed)))
            return false;
        selected=!selected;
        if(page!=Page::battle)applied=selected;
        return true;
    }
};
}
namespace pal4::mods {
inline void ValidateFormationControl(const Json& lock,const Library& library){
    using namespace formation;
    const auto& resources=lock.at("resources");
    if(!resources.contains(resource))return;
    const auto owner=resources.at(resource).get<std::string>();
    try{
        expect(resources.contains(lineupResource) && resources.at(lineupResource)==owner,
               "formation and controller must have the same selected owner");
        const auto& package=library.at(owner);
        expect(!package.verified_signer.empty() &&
               package.manifest.at("digest")==lock.at("packages").at(owner).at("digest"),"unsigned or stale lineup");
        auto read=[&](const char* path){
            const auto& bytes=package.files.at(package.manifest.at("resources").at(path).get<std::string>());
            expect(!bytes.empty() && bytes.size()<=8192,"invalid lineup policy size");
            return parse_json(bytes,path);
        };
        const auto policy=parse(read(resource),ReadFormation(read(lineupResource)),lock.at("settings").at(owner));
        for(const auto& [key,pkg]:resources.items())if(key.starts_with("combat/rate/")){
            const auto& rate=library.at(pkg.get<std::string>());
            auto bindings=parse_json(rate.files.at(rate.manifest.at("resources").at(key).get<std::string>()),key);
            for(auto name:{"next","previous"})if(bindings.contains(name))
                for(const auto& input:bindings.at(name))expect(input!=policy.key,"lineup hotkey conflicts with combat clock");
        }
    }catch(const std::exception& e){fail("formation.control",owner,resource,e.what());}
}
}
