#include "scene_springs.h"
#include "scene_timeline.h"
#include "paths.h"
#include "scene_assets.h"
#include "scene_interaction.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace pal4::mods {
namespace {
thread_local SceneReceiver receiver;
void require(bool ok,const char* what) {
    if (!ok) throw std::invalid_argument(what);
}
void fields(const Json& object,std::initializer_list<std::string_view> allowed) {
    require(object.is_object(),"Expected scene object");
    for (const auto& entry:object.items())
        require(std::find(allowed.begin(),allowed.end(),entry.key())!=allowed.end(),"Unknown scene field");
}
bool name(std::string_view id) {
    return id.size()<=64 && portable_path(id) && id.find('/')==id.npos;
}
bool modelName(std::string_view id) {
    return name(id) && id.find('.')==id.npos;
}
double number(const Json& value,double low,double high) {
    require(value.is_number(),"Expected scene number");
    const double x=value.get<double>();
    require(std::isfinite(x) && x>=low && x<=high,"Scene value out of range");
    return x;
}
template<std::size_t N>
void track(std::vector<std::array<double,N>>& out,const Json& keys,double duration) {
    require(keys.is_array() && !keys.empty() && keys.size()<=1024,"Scene track size");
    for (const auto& row:keys) {
        require(row.is_array() && row.size()==N,"Scene key arity");
        std::array<double,N> point{};
        point[0]=number(row[0],0,duration);
        require(out.empty()?point[0]==0:point[0]>out.back()[0],"Scene key order");
        for (std::size_t i=1;i<N;++i) point[i]=number(row[i],-1000000,1000000);
        out.push_back(point);
    }
}
// Reject coincident look-at anywhere between two keys, not just at endpoints.
void cameraSegment(const std::array<double,7>& a,const std::array<double,7>& b) {
    double dot=0,length=0;
    for (int i=1;i<=3;++i) {
        const double x=a[i]-a[i+3],dx=b[i]-b[i+3]-x;
        dot+=x*dx; length+=dx*dx;
    }
    const double t=length?std::clamp(-dot/length,0.,1.):0.;
    double nearest=0;
    for (int i=1;i<=3;++i) {
        const double x=std::lerp(a[i]-a[i+3],b[i]-b[i+3],t);
        nearest+=x*x;
    }
    require(nearest>=25,"Camera crosses target within near plane");
}
#include "scene_repertoire.inc"
SceneSpec parse(std::string key,std::string owner,std::string_view text) {
    require(key.starts_with("scene/") && portable_path(key) && fold(key)==key && !owner.empty(),"Scene key");
    std::vector<std::set<std::string>> names;
    const auto j=Json::parse(text.begin(),text.end(),[&](int depth,Json::parse_event_t event,Json& value){
        require(depth<=12,"Scene exceeds maximum nesting");
        if (event==Json::parse_event_t::object_start) names.emplace_back();
        if (event==Json::parse_event_t::object_end) names.pop_back();
        if (event==Json::parse_event_t::key)
            require(names.back().insert(value.get<std::string>()).second,"Duplicate scene field");
        return true;
    });
    fields(j,{"schema","map","duration","autoStart","absolute","loop","hidePlayers","camera","actors","controls","interaction","audio"});
    require(j.at("schema").is_number_integer() && j.at("schema")==1,"Scene schema");
    SceneSpec s;
    s.key=std::move(key); s.owner=std::move(owner);
    s.map=j.value("map","");
    require(s.map.empty() || (portable_path(s.map) && std::count(s.map.begin(),s.map.end(),'/')==1),"Expected world/room");
    s.duration=number(j.at("duration"),.01,3600);
    s.autoStart=j.value("autoStart",false);
    s.absolute=j.value("absolute",false);
    s.loop=j.value("loop",false);
    if(j.contains("audio")){
        s.audio=j.at("audio").get<std::string>();
        require(scene_assets::valid(s.audio) && !s.loop,"Expected local audio name on a non-looping timeline");
    }
    if (j.contains("controls")) {
        const auto& controls=j.at("controls");
        if(j.contains("interaction")){
            s.interaction=j.at("interaction");
            require(s.interaction.is_object(),"Expected interaction");
            fields(controls,{"stop","pause","resume","seek","npc","seat","cast","prop","reserve","confirm","cancel","tip","view","choice"});
        }else fields(controls,{"play","stop","pause","resume","seek"});
        std::set<std::string> handlers;
        for (const auto& [op,v]:controls.items()) {
            const auto handler=v.get<std::string>();
            require(name(handler) && handlers.insert(handler).second,"Invalid or ambiguous scene control");
            s.controls.emplace(op,handler);
        }
    }
    require(!s.loop || s.controls.contains("stop"),"Loop needs a stop action");
    require(!s.controls.contains("pause") || s.controls.contains("resume") || s.controls.contains("stop"),
            "Pause needs a resume or stop action");
    track(s.camera,j.at("camera"),s.duration);
    for (std::size_t i=0;i<s.camera.size();++i) cameraSegment(s.camera[i?i-1:0],s.camera[i]);
    const auto& actors=j.at("actors");
    require(actors.is_array() && actors.size()<=32,"Scene actor limit");
    s.hidePlayers=j.value("hidePlayers",!actors.empty());
    std::set<std::string> ids;
    for (const auto& a:actors) {
        fields(a,{"id","model","object","party","path","clips"});
        SceneActor actor;
        actor.id=a.at("id").get<std::string>();
        require(name(actor.id) && ids.insert(actor.id).second,"Duplicate or invalid scene actor");
        require(int(a.contains("model"))+int(a.contains("object"))+int(a.contains("party"))==1,"Expected one scene model source");
        if (a.contains("party")) {
            actor.party=a.at("party").get<std::string>();
            const auto sep=actor.party.find(':');
            require(sep!=std::string::npos && name(actor.party.substr(0,sep)) &&
                    name(actor.party.substr(sep+1)),"Expected package:character");
        } else if (a.contains("object")) {
            actor.object=a.at("object").get<std::string>();
            require(modelName(actor.object),"Invalid prop name");
        } else {
            actor.model=a.at("model").get<std::string>();
            if (scene_assets::scoped(actor.model))
                require(scene_assets::valid(std::string_view(actor.model).substr(6)),"Invalid scene asset");
            else require(modelName(actor.model),"Invalid actor model");
        }
        track(actor.path,a.at("path"),s.duration);
        if (a.contains("clips")) {
            const auto& clips=a.at("clips");
            require(clips.is_array() && !clips.empty() && clips.size()<=128,"Scene clip count");
            for (const auto& c:clips) {
                fields(c,{"at","clip","offset","speed","loop"});
                SceneClip clip;
                clip.at=number(c.at("at"),0,s.duration);
                require(actor.clips.empty()?clip.at==0:clip.at>actor.clips.back().at,"Scene clip order");
                clip.clip=c.at("clip").get<std::string>();
                require(scene_assets::scoped(actor.model)?scene_assets::valid(clip.clip):name(clip.clip),
                        "Invalid scene animation");
                if (c.contains("offset")) clip.offset=number(c.at("offset"),0,3600);
                if (c.contains("speed")) clip.speed=number(c.at("speed"),-16,16);
                clip.loop=c.value("loop",false);
                actor.clips.push_back(std::move(clip));
            }
        }
        require(!actor.object.empty() || !actor.clips.empty() || scene_assets::scoped(actor.model),"An actor needs an animation track");
        s.actors.push_back(std::move(actor));
    }
    require(!j.contains("interaction") || j.contains("controls"),"Interaction requires controls");
    if(s.interaction.contains("director")){
        const auto& d=s.interaction;
        fields(d,{"director","models","preload","wallet","alternate","npc","near","tracks","nativeActors","poseProfiles","liveSettings"});
        require(!s.map.empty() && !s.autoStart && !s.loop && s.audio.empty() && s.actors.empty() &&
                s.controls.size()==1 && s.controls.contains("choice") &&
                scene_assets::valid(d.at("director").get<std::string>()),"Invalid scene director");
        if(d.contains("alternate")){
            const auto alt=d.at("alternate").get<std::string>();
            require(portable_path(alt) && std::count(alt.begin(),alt.end(),'/')==1,"Invalid alternate room");
        }
        if(d.contains("liveSettings")) {
            const auto& keys=d.at("liveSettings");require(keys.is_array() && !keys.empty() && keys.size()<=64,"Invalid live settings list");
            std::set<std::string> unique;
            for(const auto& value:keys)require(value.is_string() && scene_assets::valid(value.get<std::string>()) && unique.insert(value.get<std::string>()).second,"Invalid live setting key");
        }
        (void)d.value("wallet",false);
        (void)d.value("nativeActors",false);
        if(d.contains("npc")){
            require(name(d.at("npc").get<std::string>()),"Invalid scene NPC");
            number(d.at("near"),1,1000);
        }
        const auto& models=d.at("models");
        require(models.is_object() && models.size()<=256,"Model count");
        const auto clips=[](const Json& names){
            require(names.is_array() && names.size()<=64,"Clip budget");
            for(const auto& clip:names)require(scene_assets::valid(clip.get<std::string>()),"Invalid action");
        };
        for(const auto& [id,list]:models.items()){
            require(scene_assets::valid(id),"Invalid model");clips(list);
        }
        if(d.contains("preload")){
            require(d.at("preload").is_object(),"Preload declaration");
            for(const auto& [id,list]:d.at("preload").items()){
                clips(list);
                const auto& stock=models.at(id);
                for(const auto& n:list)require(std::find(stock.begin(),stock.end(),n)!=stock.end(),"Invalid preload");
            }
        }
        if(d.contains("poseProfiles"))(void)secondary::Profiles(d);
        const auto& tracks=d.at("tracks");
        require(tracks.is_object() && tracks.size()<=32,"Track budget");
        for(const auto& [id,t]:tracks.items()){
            fields(t,{"duration","audio","camera"});
            require(scene_assets::valid(id) && scene_assets::valid(t.at("audio").get<std::string>()),"Invalid track");
            std::vector<std::array<double,7>> c;
            track(c,t.at("camera"),number(t.at("duration"),.01,3600));
            for(std::size_t i=0;i<c.size();++i)cameraSegment(c[i?i-1:0],c[i]);
        }
    }else if(s.interaction.contains("roster"))validateRepertoire(s);
    else {require(!s.controls.contains("choice"),"Choice requires repertoire");venue::validate(s);}
    return s;
}
template<std::size_t N>
auto at(const std::vector<std::array<double,N>>& keys,double seconds) {
    const auto next=std::upper_bound(keys.begin(),keys.end(),seconds,
        [](double t,const auto& key){return t<key[0];});
    require(next!=keys.begin(),"Scene track has no initial key");
    auto p=*(next-1);
    if (next!=keys.end()) {
        const double u=(seconds-p[0])/((*next)[0]-p[0]);
        for (std::size_t i=1;i<N;++i) p[i]=std::lerp(p[i],(*next)[i],u);
    }
    return p;
}
}

void SceneCatalog::add(std::string key,std::string owner,std::string_view text) {
    require(!scenes_.contains(key) && scenes_.size()<64 && text.size()<=262144 &&
            bytes_+text.size()<=2097152,"Duplicate scene or scene budget exceeded");
    auto s=parse(key,std::move(owner),text);
    for (const auto& [other,t]:scenes_) {
        require(!s.autoStart || !t.autoStart || (!s.map.empty() && !t.map.empty() && s.map!=t.map),
                "Ambiguous automatic scene on this map");
        if (s.owner==t.owner)
            for (const auto& [op,handler]:s.controls)
                for (const auto& [prior,method]:t.controls)
                    require(handler!=method,"Ambiguous scene action");
    }
    scenes_.emplace(std::move(key),std::move(s));
    bytes_+=text.size();
}
std::optional<SceneCommand> SceneCatalog::action(std::string_view owner,std::string_view handler,std::int32_t value) const {
    if (value>=0)
        for (const auto& [key,s]:scenes_)
            if (owner==s.owner)
                for (const auto& [op,method]:s.controls)
                    if (handler==method) return SceneCommand{key,op,value};
    return {};
}
SceneTimeline::SceneTimeline(SceneSpec spec,ScenePoint origin):spec_(std::move(spec)) {
    require(std::isfinite(spec_.duration) && spec_.duration>0,"Invalid scene duration");
    if (!spec_.absolute) origin_=origin;
}
void SceneTimeline::seek(double seconds) {
    require(std::isfinite(seconds),"Invalid scene time");
    seconds_=std::clamp(seconds,0.,spec_.duration);
}
bool SceneTimeline::advance(double delta) {
    require(std::isfinite(delta) && delta>=0,"Invalid scene delta");
    if (paused_) return true;
    if (!spec_.loop && seconds_>=spec_.duration) return false;
    const double next=seconds_+delta;
    seek(spec_.loop?std::fmod(next,spec_.duration):next);
    return true;
}
SceneFrame SceneTimeline::frame() const {
    SceneFrame f;
    const auto camera=at(spec_.camera,seconds_);
    for (int i=0;i<3;++i) {
        f.eye[i]=origin_[i]+float(camera[i+1]);
        f.target[i]=origin_[i]+float(camera[i+4]);
    }
    for (const auto& a:spec_.actors) {
        auto& p=f.actors.emplace_back();
        const auto row=at(a.path,seconds_);
        for (int i=0;i<3;++i) p.position[i]=origin_[i]+float(row[i+1]);
        p.yaw=float(row[4]);
        if (a.clips.empty()) continue;
        const auto next=std::upper_bound(a.clips.begin(),a.clips.end(),seconds_,
            [](double t,const SceneClip& c){return t<c.at;});
        require(next!=a.clips.begin(),"Scene clip has no initial key");
        const auto& clip=*(next-1);
        p.clip=clip.clip;
        p.time=clip.offset+(seconds_-clip.at)*clip.speed;
        p.loop=clip.loop;
    }
    return f;
}
float ScenePose::sample(float duration) const {
    require(std::isfinite(duration) && duration>0,"Invalid clip duration");
    if (!loop) return float(std::clamp(time,0.,double(duration)));
    const auto local=std::fmod(time,double(duration));
    return float(local<0?local+duration:local);
}
void BindSceneActions(SceneReceiver bind) { receiver=std::move(bind); }
void SceneAction(std::string_view owner,std::string_view handler,std::int32_t result) {
    if (receiver && result>=0) receiver(owner,handler,result);
}
}
