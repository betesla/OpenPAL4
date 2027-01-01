#pragma once
#include "core/mods/frame_control_file.h"
#include "core/mods/navigation.h"
#include <cmath>

namespace pal4::mods::navigation {
using controls::Document;
using controls::Token;
using controls::Check;
using controls::Fields;

inline int Integer(const Document& value,int low,int high){
    Check(value.is_number_integer() && value>=low && value<=high,"navigation integer outside range");
    return value.get<int>();
}
inline int Integer(const Document& d,const char* k,int maximum,int fallback=0){
    return d.contains(k)?Integer(d.at(k),0,maximum):fallback;
}
inline Condition When(const Document& d){
    Condition c{Integer(d,"stage",999999),Integer(d,"from",999999),Integer(d,"to",999999,999999),
                Integer(d,"slot",47),Integer(d,"value",999999)};
    Check(c.first<=c.last,"reversed waypoint range");
    return c;
}
inline Point Position(const Document& p){
    Check(p.is_array() && p.size()==3,"navigation vector expected");
    Point result{};
    for(unsigned i=0;i<3;++i){
        Check(p[i].is_number(),"numeric coordinates required");
        result[i]=p[i].get<float>();
        Check(std::isfinite(result[i]) && std::abs(result[i])<1.e7f,"invalid navigation position");
    }
    return result;
}
inline std::string Maybe(const Document& d,const char* key){
    return d.contains(key)?Token(d.at(key)):std::string{};
}
inline Route ParseRoute(const Document& d){
    Fields(d,{"world","room","event","at","spawn","yaw","label","slot","value","leader","from","to","fly","via",
              "notice","entry","active","portal","object","visible","command"});
    Route r;
    r.world=Token(d.at("world"));
    r.room=d.at("room")==""?"":Token(d.at("room"));
    r.event=Maybe(d,"event");
    r.when=When(d);
    r.label=d.at("label").get<std::string>();
    r.notice=d.value("notice",std::string{});
    r.via=Maybe(d,"via");
    r.object=Maybe(d,"object");
    r.visible=d.value("visible",false);
    r.leader=Integer(d,"leader",3,-1);
    r.active=d.value("active",false);
    r.portal=d.value("portal",false);
    r.fly=d.value("fly",false);
    r.place=d.contains("at");
    if(r.place)r.at=Position(d.at("at"));
    if(d.contains("spawn"))r.spawn=Position(d.at("spawn"));
    r.yaw=d.value("yaw",0.f);
    Check(!r.label.empty() && r.label.size()<=160 && r.notice.size()<=256 && std::abs(r.yaw)<=3600 &&
          (r.place || !r.notice.empty()) && (!r.active || !r.event.empty()),"invalid waypoint");
    if(d.contains("command")){
        const auto& cmd=d.at("command");
        Fields(cmd,{"item","ensure","minimum","below","clearTimer","function","hide"});
        r.command={Integer(cmd,"item",65535),Integer(cmd,"ensure",99),Integer(cmd,"minimum",99),Integer(cmd,"below",99),
                   cmd.value("clearTimer",false),Token(cmd.at("function")),Maybe(cmd,"hide")};
        Check(!r.notice.empty() && !r.room.empty() && !r.portal &&
              (r.command.item || !(r.command.ensure || r.command.minimum || r.command.below)),
              "a local navigation command needs confirmation and valid item");
    }
    if(d.contains("entry")){
        const auto& entry=d.at("entry");
        Fields(entry,{"slot","value","function","notice"});
        r.entry=When(entry);
        r.entryFunction=Token(entry.at("function"));
        r.entryNotice=entry.at("notice").get<std::string>();
        Check(!r.entryNotice.empty() && r.entryNotice.size()<=256,"invalid entry warning");
    }
    return r;
}
inline Transit ParseTransit(const Document& d){
    Fields(d,{"stage","source","world","room","event","function","spawn","story","through","then","intermediate","from","to","alternate"});
    Transit t;
    t.when=When(d);
    t.source=Token(d.at("source"));
    t.world=Token(d.at("world"));
    t.room=d.at("room")==""?"":Token(d.at("room"));
    t.event=Token(d.at("event"));
    t.function=Token(d.at("function"));
    t.story=d.value("story",false);
    if(!t.story)t.spawn=Position(d.at("spawn"));
    t.through=Maybe(d,"through");
    t.then=Maybe(d,"then");
    t.intermediate=Maybe(d,"intermediate");
    Check(t.through.empty()==t.then.empty(),"missing transit continuation");
    if(d.contains("alternate")){
        const auto& via=d.at("alternate");
        Fields(via,{"object","function","room","spawn"});
        t.object=Token(via.at("object"));
        t.alternateFunction=Token(via.at("function"));
        t.alternateRoom=Token(via.at("room"));
        t.alternateSpawn=Position(via.at("spawn"));
    }
    return t;
}
template<class Reader> Policy Read(const Document& lock,Reader read){
    Policy p;
    const auto& resources=lock.at("resources");
    for(const std::string key:{"navigation/click","navigation/waypoints"}){
        if(!resources.contains(key))continue;
        const auto owner=resources.at(key).get<std::string>();
        const std::string text=read(key,owner);
        Check(text.size()<=2097152,"navigation document too large");
        const Document doc=Document::parse(text);
        Check(doc.at("format").is_number_integer() && doc.at("format")==1,"unknown navigation format");
        const auto& settings=lock.at("settings").at(owner);
        auto setting=[&](const char* field)->const Document&{return settings.at(Token(doc.at(field)));};
        if(key=="navigation/click"){
            Fields(doc,{"format","toggle","enabled","arrive_radius","click_slop_px","speed_multiplier",
                        "lock_camera_during_walk","camera_hold_ms","max_walk_ms","auto_detour"});
            p.click={setting("enabled").template get<bool>(),setting("lock_camera_during_walk").template get<bool>(),
                       setting("auto_detour").template get<bool>(),Integer(setting("arrive_radius"),0,40),
                       Integer(setting("click_slop_px"),2,20),Integer(setting("speed_multiplier"),5,20),
                       Integer(setting("camera_hold_ms"),0,60000),Integer(setting("max_walk_ms"),0,600000),
                       controls::ParseChord(doc.at("toggle").get<std::string>())};
            Check(p.click.toggle.has_value(),"invalid movement shortcut");
            continue;
        }
        Fields(doc,{"format","key","blocks","transits","routes"});
        auto keyName=setting("key").template get<std::string>();
        if(keyName=="GraveAccent")keyName="\x60";
        if(!keyName.empty()){
            p.open=controls::ParseChord(keyName);
            Check(p.open && p.open!=p.click.toggle,"waypoint key invalid or conflicts with click toggle");
        }
        for(const char* table:{"blocks","transits","routes"})
            Check(doc.at(table).is_array() && doc.at(table).size()<=4096,"navigation table invalid");
        for(const auto& b:doc.at("blocks")){
            Fields(b,{"world","stage","to","from","slot","value","via"});
            p.blocks.push_back({When(b),Token(b.at("world")),b.value("via",false)});
        }
        for(const auto& t:doc.at("transits"))p.transits.push_back(ParseTransit(t));
        for(const auto& r:doc.at("routes"))p.routes.push_back(ParseRoute(r));
        Check(!p.routes.empty(),"empty waypoint table");
    }
    return p;
}
}
