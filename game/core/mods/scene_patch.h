#pragma once
#include "core/mods/scene_timeline.h"
#include "scene_director.h"
#include <utility>

namespace pal4::mods::directed {
// Only replace tracks for roles already staged and clips already loaded.
// Every channel is bounded by the original track validator. There is no
// decoder, resource discovery or character allocation on the sampling path.
struct Tracks {
    std::optional<SceneTimeline> edited;
    std::set<unsigned> hidden;

    void patch(const SceneTimeline& clock,const ScenePoint& origin,const Json& cmd){
        const auto& base=clock.spec();
        for(const auto& entry:cmd.items()){
            const auto& k=entry.key();
            need(k=="op" || k=="reset" || k=="actors" || k=="camera" || k=="hide" || k=="sample","Unknown patch channel");
        }
        const bool reset=cmd.value("reset",false);
        auto masked=reset?std::set<unsigned>{}:hidden;
        const auto actors=cmd.value("actors",Json::array());
        need(actors.is_array() && actors.size()<=32,"Actor patch budget");
        Json normalized={{"schema",1},{"duration",3600},{"actors",Json::array()},
                         {"camera",cmd.contains("camera")?cmd.at("camera"):Json::array({{0,0,1,40,0,0,0}})}};
        std::set<unsigned> selected;
        std::vector<unsigned> order;
        for(const auto& row:actors){
            const auto i=actor(base,row.at("role"));
            need(selected.insert(i).second,"Duplicate patch role");
            order.push_back(i);
            const auto& src=base.actors.at(i);
            need(src.model.starts_with("asset:"),"Expected declared model");
            for(const auto& field:row.items())
                need(field.key()=="role" || field.key()=="path" || field.key()=="clips" || field.key()=="hidden",
                     "Unknown actor patch field");
            Json item={{"id",src.id},{"model",src.model},{"path",row.contains("path")?row.at("path"):Json::array({{0,0,0,0,0}})}};
            if(row.contains("clips")){
                for(const auto& cue:row.at("clips"))checkClip(src,text(cue.at("clip"),64));
                item["clips"]=row.at("clips");
            }
            if(row.contains("hidden")){
                if(row.at("hidden").get<bool>())masked.insert(i);
                else masked.erase(i);
            }
            normalized["actors"].push_back(std::move(item));
        }
        SceneCatalog validation;
        validation.add(base.key,base.owner,normalized.dump());
        const auto& patch=validation.all().at(base.key);
        auto next=(!reset && edited)?edited->spec():base;
        // Overlay keys are relative to receipt time; evaluating the unmodified
        // channels must continue at the original media clock, including pauses.
        const auto t=clock.seconds();
        auto rebase=[t](auto& dest,const auto& src){
            dest=src;
            for(auto& key:dest)key[0]+=t;
        };
        if(cmd.contains("camera"))rebase(next.camera,patch.camera);
        for(std::size_t n=0;n<order.size();++n){
            auto& dst=next.actors.at(order[n]);
            const auto& track=patch.actors.at(n);
            if(actors[n].contains("path"))rebase(dst.path,track.path);
            if(actors[n].contains("clips")){
                dst.clips=track.clips;
                for(auto& key:dst.clips)key.at+=t;
            }
        }
        edited.emplace(std::move(next),origin);
        hidden=std::move(masked);
    }
    SceneFrame sample(const SceneTimeline& clock){
        if(!edited)return clock.frame();
        edited->seek(clock.seconds());
        return edited->frame();
    }
};
}
