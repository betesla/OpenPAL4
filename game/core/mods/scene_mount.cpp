#include "scene_timeline.h"
#include "mount_contract.h"
#include "paths.h"
#include "scene_assets.h"
#include "media_track.h"

namespace pal4::mods {
void ValidateScenes(const Json& lock,const Library& library) {
    SceneCatalog catalog;
    const auto& resources=lock.at("resources");
    for (const auto& [key,source]:resources.items()) {
        if(key.starts_with("media/track/") && !resources.contains("scene/"+key.substr(12)))
            fail("scene.media",source.get<std::string>(),key,"Missing media target scene");
        if(key.starts_with("vfs/scene-audio/") || key.starts_with("stream/scene-audio/")){
            const auto prefix=key.substr(0,key.find('/'))+"/scene-audio/"+source.get<std::string>()+"/";
            if(!key.starts_with(prefix) || !key.ends_with(".mp3") || key.size()<=prefix.size()+4 ||
               !scene_assets::valid(key.substr(prefix.size(),key.size()-prefix.size()-4)))
                fail("scene.audio.owner",source.get<std::string>(),key,"Expected local scene audio");
        }
        if (!scene_assets::registered(key)) continue;
        const auto owner=source.get<std::string>();
        if (!scene_assets::owned(key,owner))
            fail("scene.asset.owner",owner,key,"Invalid private asset path or foreign package namespace");
    }
    for (const auto& [key,source]:lock.at("resources").items()) {
        if (!key.starts_with("scene/")) continue;
        const auto owner=source.get<std::string>();
        try {
            const auto& package=library.at(owner);
            const auto& manifest=package.manifest;
            const auto& expected=lock.at("packages").at(owner);
            if (package.verified_signer.empty() || manifest.at("id")!=source ||
                manifest.at("digest")!=expected.at("digest") || manifest.at("version")!=expected.at("version"))
                fail("scene.trust",owner,key,"Scene must come from the locked signed package");
            const auto member=manifest.at("resources").at(key).get<std::string>();
            if (!portable_path(member) || !member.starts_with("content/"))
                fail("scene.source",owner,key,"Expected a scene under content/");
            catalog.add(key,owner,package.files.at(member));
            const auto& scene=catalog.all().at(key);
            const auto track="media/track/"+key.substr(6);
            if(resources.contains(track)){
                const auto& cues=library.at(resources.at(track).get<std::string>());
                if(cues.verified_signer!=package.verified_signer)
                    fail("scene.media",owner,track,"Media and scene signer mismatch");
                const auto path=cues.manifest.at("resources").at(track).get<std::string>();
                if(!path.starts_with("content/") || !portable_path(path))
                    fail("scene.media",owner,track,"Invalid media track source");
                (void)MediaTrack::Bind(cues.files.at(path),scene);
            }
            auto checkAudio=[&](const std::string& name){
                const auto audio="scene-audio/"+owner+"/"+name+".mp3";
                const auto local="vfs/"+audio,stream="stream/"+audio;
                if(resources.contains(local)==resources.contains(stream) ||
                   resources.at(resources.contains(local)?local:stream)!=source)
                    fail("scene.audio",owner,key,"Missing or ambiguous local scene audio");
            };
            if(!scene.audio.empty())checkAudio(scene.audio);
            if(!scene.interaction.is_null() && scene.interaction.value("wallet",true)){
                const auto wallet="economy/venue/"+owner;
                if(!resources.contains(wallet)||resources.at(wallet)!=source)
                    fail("scene.wallet",owner,key,"Missing venue allowance");
            }
            auto actors=scene.actors;
            if(scene.interaction.contains("director")){
                const auto& d=scene.interaction;
                const auto& providers=lock.at("providers").at("scene.director");
                const auto& offer=manifest.at("provides").at("scene.director");
                if(std::find(providers.begin(),providers.end(),owner)==providers.end() ||
                   !matches(offer.at("version").get<std::string>(),"^1.0.0") ||
                   !offer.at("structured").contains(d.at("director").get<std::string>()))
                    fail("scene.director",owner,key,"Inactive director");
                if(d.contains("liveSettings"))for(const auto& key:d.at("liveSettings")){
                    const auto settings=manifest.value("settings",Json::object());
                    if(!settings.contains(key.get<std::string>()) || !settings.at(key.get<std::string>()).value("live",false))
                        fail("scene.live",owner,key.get<std::string>(),"Live setting not authorized by signed package");
                }
                for(const auto& [id,t]:d.at("tracks").items())checkAudio(t.at("audio").get<std::string>());
                for(const auto& [id,clips]:d.at("models").items()){
                    auto& actor=actors.emplace_back();actor.model="asset:"+id;
                    for(const auto& clip:clips)actor.clips.emplace_back().clip=clip.get<std::string>();
                }
            }
            if(scene.interaction.contains("roster")){
                const auto& songs=scene.interaction.at("songs");
                for(const auto& song:songs)checkAudio(song.at("audio").get<std::string>());
                for(const auto& member:scene.interaction.at("roster")){
                    auto& a=actors.emplace_back();
                    a.model="asset:"+member.at("id").get<std::string>();
                    a.clips.emplace_back().clip="idle";
                    for(const auto& song:songs)a.clips.emplace_back().clip=song.at("clip").get<std::string>();
                }
            }
            for (const auto& actor:actors) {
                if (!scene_assets::scoped(actor.model)) continue;
                const auto prefix=scene_assets::folder(owner,actor.model);
                const auto check=[&](const std::string& member) {
                    const auto path=prefix+member;
                    const auto local="vfs/"+path,stream="stream/"+path;
                    if (resources.contains(local)==resources.contains(stream))
                        fail("scene.asset.source",owner,key,"Missing or ambiguous stage member",{{"member",path}});
                    const auto& asset=resources.contains(local)?local:stream;
                    if (resources.at(asset)!=source || !manifest.at("resources").contains(asset))
                        fail("scene.asset.owner",owner,key,"Scene cannot borrow another package's actor");
                    const auto file=manifest.at("resources").at(asset).get<std::string>();
                    if (!file.starts_with("content/") || !portable_path(file) || !package.files.contains(file) ||
                        package.files.at(file).empty())
                        fail("scene.asset.source",owner,key,"Expected a signed nonempty actor member",{{"member",path}});
                };
                check("model.dff");
                for (const auto& clip:actor.clips) check(scene_assets::animation(clip.clip));
            }
            for (const auto& [op,method]:scene.controls) {
                if (!manifest.contains("entry") && !manifest.contains("wasm"))
                    fail("scene.action",owner,key,"Expected executable UI action provider");
                ValidateAction(lock,library,owner,method);
            }
        } catch (const ModError&) { throw; }
          catch (const std::exception& e) { fail("scene.invalid",owner,key,e.what()); }
    }
}
}
