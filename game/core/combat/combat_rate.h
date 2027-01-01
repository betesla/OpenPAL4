#pragma once
#include "../mods/mods.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace pal4::mods::rate {
// Declarative relative rates for the combat simulation only. A host owns
// current selections for its lifetime; no mutable state lives in a package.
struct Level { std::string value; int permille{}; };
struct Track {
    std::string key,owner,title;
    std::vector<Level> levels;
    std::vector<std::string> next,previous;
    unsigned index{},hintMs{2000};
    bool hints{true},gamepad{true},panel{true},persistLevel{},transientLevel{};
    std::string levelSetting;
    Json liveRevision=nullptr;

    const Level& current()const{return levels.at(index);}
    int binding(std::string_view input) const {
        if(!gamepad && input.starts_with("Pad."))return 0;
        for(const auto& name:next)if(name==input)return 1;
        for(const auto& name:previous)if(name==input)return -1;
        return 0;
    }
    void cycle(int delta){
        const auto count=static_cast<unsigned>(levels.size());
        index=(index+(delta>0?1:count-1))%count;
    }
};
inline void check(bool ok,const char* error){if(!ok)throw std::invalid_argument(error);}
inline void fields(const Json& value,std::initializer_list<std::string_view> allowed){
    check(value.is_object(),"expected combat rate object");
    for(const auto& [name,_]:value.items())
        check(std::find(allowed.begin(),allowed.end(),name)!=allowed.end(),"unknown combat rate field");
}
inline std::string text(const Json& raw,std::size_t size){
    const auto& value=raw.get_ref<const std::string&>();
    check(!value.empty() && value.size()<=size &&
          std::none_of(value.begin(),value.end(),[](unsigned char c){return c<32 || c==127;}),"invalid combat rate text");
    return value;
}
inline unsigned integer(const Json& raw,unsigned low,unsigned high){
    check(raw.is_number_integer() && raw>=low && raw<=high,"combat rate integer out of bounds");
    return raw.get<unsigned>();
}
inline bool button(const std::string& value){
    if(value=="Pad.LB" || value=="Pad.RB" || value=="Pad.X" || value=="Pad.Y")return true;
    for(int i=1;i<=12;i++)if(value=="F"+std::to_string(i))return true;
    return false;
}
struct Bank {
    std::vector<Track> tracks;
    void add(const std::string& key,const std::string& owner,const Json& doc,const Json& settings){
        check(key.starts_with("combat/rate/") && key.size()>12 && key.find('/',12)==key.npos &&
              tracks.size()<4,"invalid or excessive combat rate channels");
        fields(doc,{"format","domain","title","levels","next","previous","default","hintMs","panel","settings","persist"});
        check(integer(doc.at("format"),1,1)==1 && doc.at("domain")=="combat","unknown rate domain or format");
        Track t;
        t.key=key;t.owner=owner;t.title=text(doc.at("title"),36);
        if(doc.contains("hintMs"))t.hintMs=integer(doc.at("hintMs"),0,10000);
        t.panel=doc.value("panel",true);
        t.persistLevel=doc.value("persist",false);
        const auto& levels=doc.at("levels");
        check(levels.is_array() && !levels.empty() && levels.size()<=8,"expected one to eight levels");
        std::set<std::string> names,keys;
        for(const auto& row:levels){
            fields(row,{"value","permille"});
            auto label=text(row.at("value"),12);
            check(names.insert(label).second,"duplicate rate name");
            t.levels.push_back({label,int(integer(row.at("permille"),100,10000))});
        }
        for(auto name:{"next","previous"})if(doc.contains(name)){
            auto& into=std::string_view(name)=="next"?t.next:t.previous;
            const auto& list=doc.at(name);
            check(list.is_array() && list.size()<=8,"bad binding list");
            for(const auto& item:list){
                auto code=text(item,16);
                check(button(code) && keys.insert(code).second,"unknown or duplicate binding");
                for(const auto& other:tracks)
                    for(const auto* bindings:{&other.next,&other.previous})
                        check(std::find(bindings->begin(),bindings->end(),code)==bindings->end(),"conflicting rate binding");
                into.push_back(std::move(code));
            }
        }
        auto selected=doc.contains("default")?text(doc.at("default"),12):t.levels.front().value;
        check(names.contains(selected),"unknown default level");
        if(doc.contains("settings")){
            const auto& keys_=doc.at("settings");
            fields(keys_,{"level","hints","gamepad"});
            auto read=[&](const char* k)->const Json&{return settings.at(text(keys_.at(k),80));};
            if(keys_.contains("level")){t.levelSetting=text(keys_.at("level"),80);selected=text(read("level"),12);}
            if(keys_.contains("hints"))t.hints=read("hints").get<bool>();
            if(keys_.contains("gamepad"))t.gamepad=read("gamepad").get<bool>();
        }
        check(!t.persistLevel || !t.levelSetting.empty(),"persist requires a level setting");
        check(names.contains(selected),"unknown selected level");
        while(t.current().value!=selected)++t.index;
        tracks.push_back(std::move(t));
    }
    double multiplier()const{
        double product=1;
        for(const auto& track:tracks)product*=track.current().permille/1000.;
        return std::clamp(product,.1,10.);
    }
    // Preserve the complete time integral even at fractional tiers. Splitting
    // steps, not repeating input/render/mixer work, keeps collision slices small.
    void adjust(unsigned& count,float& seconds) const{
        if(tracks.empty() || !count || !(seconds>0.f) || !std::isfinite(seconds))return;
        const auto factor=multiplier();
        if(std::abs(factor-1.)<1e-9)return;
        const auto scaled=std::min(30.,count*factor);
        count=static_cast<unsigned>(std::clamp(std::ceil(scaled),1.,30.));
        seconds=static_cast<float>(seconds*(scaled/count));
    }
};
} // namespace pal4::mods::rate

namespace pal4::mods {
inline void ValidateCombatRates(const Json& lock,const Library& library){
    rate::Bank bank;
    for(const auto& [key,choice]:lock.at("resources").items()){
        if(!key.starts_with("combat/rate/"))continue;
        const auto owner=choice.get<std::string>();
        try{
            const auto& package=library.at(owner);
            rate::check(!package.verified_signer.empty() &&
                package.manifest.at("digest")==lock.at("packages").at(owner).at("digest"),"unverified combat rate");
            const auto& bytes=package.files.at(package.manifest.at("resources").at(key).get<std::string>());
            rate::check(!bytes.empty() && bytes.size()<=16384,"invalid combat rate document size");
            const auto settings=lock.contains("settings") && lock.at("settings").contains(owner)
                ?lock.at("settings").at(owner):Json::object();
            const auto doc=parse_json(bytes,key);
            if(doc.value("persist",false)){
                const auto field=doc.at("settings").at("level").get<std::string>();
                const auto& setting=package.manifest.at("settings").at(field);
                const auto& caps=lock.at("capabilities");
                rate::check(setting.value("live",false) && setting.at("type")=="string" &&
                    std::find(caps.begin(),caps.end(),"vk.combat.rate.persist@1")!=caps.end(),
                    "persisted level requires signed live setting and capability");
            }
            bank.add(key,owner,doc,settings);
        }catch(const std::exception& e){
            fail("combat.rate.invalid",owner,key,e.what());
        }
    }
}
}
