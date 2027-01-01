#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <vector>
namespace pal4::mods {
struct MediaCue { std::uint64_t start{},end{};std::string actor,clip,text; };
struct MediaMark { std::uint64_t at{};std::string name; };
struct MediaTrack {
    using Json=nlohmann::json;
    template<class Scene>
    static MediaTrack Bind(std::string_view text,const Scene& scene){
        if(scene.audio.empty())throw std::runtime_error("Media track requires scene audio");
        std::set<std::string> ids;
        for(const auto& actor:scene.actors)ids.insert(actor.id);
        auto out=Parse(text,ids,static_cast<std::uint64_t>(scene.duration*1000));
        for(const auto& cue:out.expressions){
            auto a=std::find_if(scene.actors.begin(),scene.actors.end(),[&](const auto& item){return item.id==cue.actor;});
            if(a==scene.actors.end() || std::none_of(a->clips.begin(),a->clips.end(),[&](const auto& clip){return clip.clip==cue.clip;}))
                throw std::runtime_error("Media expression clip not declared by actor");
        }
        return out;
    }
    std::vector<MediaCue> expressions,subtitles;std::vector<MediaMark> markers;
    static MediaTrack Parse(std::string_view text,const std::set<std::string>& actors,std::uint64_t duration) {
        if(text.size()>256*1024 || !duration || duration>3600000)throw std::runtime_error("media track size/duration");
        std::vector<std::set<std::string>> keys;
        auto j=Json::parse(text.begin(),text.end(),[&](int depth,Json::parse_event_t event,Json& value){
            if(depth>10)throw std::runtime_error("media track nesting");
            if(event==Json::parse_event_t::object_start)keys.emplace_back();
            if(event==Json::parse_event_t::object_end)keys.pop_back();
            if(event==Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second)throw std::runtime_error("duplicate media field");return true;});
        auto fields=[](const Json& v,std::initializer_list<const char*> allowed){
            if(!v.is_object())throw std::runtime_error("media object required");
            for(const auto& [key,_]:v.items())if(std::find(allowed.begin(),allowed.end(),key)==allowed.end())throw std::runtime_error("unknown media field");};
        auto time=[&](const Json& v){if(!v.is_number_unsigned() && (!v.is_number_integer() || v.get<std::int64_t>()<0))throw std::runtime_error("media time");auto n=v.get<std::uint64_t>();if(n>duration)throw std::runtime_error("media time outside scene");return n;};
        auto string=[](const Json& v,std::size_t limit){if(!v.is_string())throw std::runtime_error("media text");auto s=v.get<std::string>();if(s.empty() || s.size()>limit || s.find('\0')!=s.npos)throw std::runtime_error("media text limit");return s;};
        fields(j,{"schema","expressions","subtitles","markers"});if(j.at("schema")!=1)throw std::runtime_error("media schema");
        MediaTrack out;
        for(const auto* kind:{"expressions","subtitles","markers"}) {
            const auto rows=j.value(kind,Json::array());if(!rows.is_array() || rows.size()>512)throw std::runtime_error("media track count");
            for(const auto& row:rows){
                if(std::string_view(kind)=="markers") {fields(row,{"at","name"});out.markers.push_back({time(row.at("at")),string(row.at("name"),96)});continue;}
                MediaCue cue;
                if(std::string_view(kind)=="expressions") {fields(row,{"start","end","actor","clip"});cue.actor=string(row.at("actor"),96);cue.clip=string(row.at("clip"),96);if(!actors.contains(cue.actor) || cue.clip.find_first_of("/\\")!=cue.clip.npos)throw std::runtime_error("media expression actor/clip");}
                else {fields(row,{"start","end","text"});cue.text=string(row.at("text"),512);}
                cue.start=time(row.at("start"));cue.end=time(row.at("end"));if(cue.start>=cue.end)throw std::runtime_error("media cue interval");
                auto& dest=cue.actor.empty()?out.subtitles:out.expressions;
                for(const auto& prior:dest)if((cue.actor.empty() || cue.actor==prior.actor) && cue.start<prior.end && prior.start<cue.end)throw std::runtime_error("overlapping media cues");
                dest.push_back(std::move(cue));
            }
        }
        std::set<std::string> markNames;for(const auto& m:out.markers)if(!markNames.insert(m.name).second)throw std::runtime_error("duplicate media marker");
        return out;
    }
    const MediaMark* marker(std::uint64_t ms)const noexcept {
        const MediaMark* result=nullptr;for(const auto& item:markers)if(item.at<=ms && (!result || item.at>=result->at))result=&item;return result;
    }
    const MediaCue* expression(std::string_view actor,std::uint64_t ms)const noexcept {for(const auto& cue:expressions)if(cue.actor==actor && cue.start<=ms && ms<cue.end)return &cue;return nullptr;}
    const MediaCue* subtitle(std::uint64_t ms)const noexcept {for(const auto& cue:subtitles)if(cue.start<=ms && ms<cue.end)return &cue;return nullptr;}
};
}
