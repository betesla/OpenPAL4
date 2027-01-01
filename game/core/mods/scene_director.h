#pragma once
// Included after scene_timeline.h. No guest, game or renderer dependencies.
#include <algorithm>
#include <cmath>
#include <set>
#include <cstdint>

namespace pal4::mods::directed {
inline void need(bool ok,const char* why){if(!ok)throw std::invalid_argument(why);}
inline int index(const Json& j,int lo,int hi){
    need(j.is_number_integer() && j>=lo && j<=hi,"Director integer out of bounds");
    return j.get<int>();
}
inline std::string text(const Json& j,unsigned limit=128){
    const auto& s=j.get_ref<const std::string&>();
    need(!s.empty() && s.size()<=limit && s.find('\0')==s.npos,"Invalid director text");
    return s;
}
inline unsigned actor(const SceneSpec& s,const Json& role){
    const auto id=text(role,64);
    for(unsigned i=0;i<s.actors.size();++i)if(s.actors[i].id==id)return i;
    throw std::invalid_argument("Unknown role: "+id);
}
inline void checkClip(const SceneActor& a,const std::string& name){
    need(std::any_of(a.clips.begin(),a.clips.end(),[&](const auto& cue){return cue.clip==name;}),"Unbound action");
}
// Reuse ordinary timeline validation (including camera intersections and
// animation key ordering), then require all assets from the signed allowlist.
inline SceneSpec spawn(const SceneSpec& origin,Json cmd) {
    const auto& j=origin.interaction;
    need(j.contains("director") && cmd.at("op")=="scene.spawn","Expected director scene");
    cmd.erase("op");
    if(cmd.contains("track")){
        const auto& t=j.at("tracks").at(text(cmd.at("track"),64));
        cmd.erase("track");
        cmd["audio"]=t.at("audio");cmd["duration"]=t.at("duration");
        auto camera=t.at("camera");
        const auto dx=cmd.value("shift",0.);
        const auto pivot=cmd.value("pivot",0.);
        const auto sign=cmd.value("reverse",false)?-1.:1.;
        const auto scale=cmd.value("distance",1.);
        need(scale>=.5 && scale<=4,"Invalid camera distance");
        for(auto& k:camera){
            for(int n=1;n<=3;++n){const double v=k[n+3];k[n]=v+(k[n].get<double>()-v)*scale;}
            for(int i:{1,4})k[i]=dx+sign*k[i].get<double>();
            for(int i:{3,6})k[i]=pivot+sign*(k[i].get<double>()-pivot);
        }
        cmd["camera"]=std::move(camera);
        for(auto key:{"shift","pivot","reverse","distance"})cmd.erase(key);
    }else need(!cmd.contains("audio"),"Use a declared track");
    need(!cmd.contains("interaction")&&!cmd.contains("controls")&&!cmd.contains("autoStart")&&
         !cmd.contains("map")&&!cmd.contains("loop"),"Nested scene control");
    cmd["schema"]=1;
    const auto& models=j.at("models");
    need(cmd.at("actors").is_array() && cmd.at("actors").size()<=32,"Scene actor budget");
    for(auto& a:cmd.at("actors")){
        const auto model=text(a.at("model"),64);
        const auto& allowed=models.at(model);
        a["model"]="asset:"+model;
        need(allowed.empty()==!a.contains("clips"),"Missing animated role or invalid prop");
        if(!allowed.empty())for(const auto& c:a.at("clips"))
            need(std::find(allowed.begin(),allowed.end(),c.at("clip"))!=allowed.end(),"Undeclared clip");
    }
    SceneCatalog parser;
    parser.add(origin.key,origin.owner,cmd.dump());
    auto out=parser.all().at(origin.key);
    for(auto& a:out.actors){
        // Spare clips are registered, but not scheduled in the playing range.
        // Demand explicit preloads: never expand every clip in a large bank.
        if(!j.contains("preload") || !j.at("preload").contains(a.model.substr(6)))continue;
        for(const auto& name:j.at("preload").at(a.model.substr(6)))
            a.clips.push_back({out.duration+1.,1.,0.,name.get<std::string>(),false});
    }
    return out;
}

struct Panel {
    std::map<std::string,std::string> captions;
    std::map<int,int> bindings;
    void present(const Json& buttons) {
        need(buttons.is_array() && buttons.size()<=32,"Panel size");
        Panel next;
        for(const auto& b:buttons){
            const auto id=index(b.at("id"),0,INT32_MAX);
            const int slot=b.contains("slot")?index(b.at("slot"),0,31):id;
            need(slot<32 && next.bindings.emplace(slot,id).second,"Conflicting UI slot");
            next.captions.emplace(std::to_string(slot),text(b.at("text"),128));
        }
        *this=std::move(next);
    }
};
struct Timer {std::string id;double seconds;};
struct Session {
    std::string key,held;
    Json state=Json::object();
    Json liveRevision=nullptr,liveSettings=Json::object();
    Panel panel;
    ScenePoint position{};
    std::vector<Timer> timers;
    std::uint64_t world{};
    bool nearNpc{};
};
}
