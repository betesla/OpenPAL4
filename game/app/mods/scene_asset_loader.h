#pragma once
#include "core/mods/scene_assets.h"
#include "scene_asset_loader_packed.h"
#include "core/mods/scene_timeline.h"
#include "core/resources/mounted_resource.h"
#include "core/characters/actor_dff_source.h"
#include "core/characters/original_actor.h"
#include "core/characters/original_animation.h"
#include "core/effects/image_texture.h"
#include "core/base/low_memory.h"
#include "core/scene/compact_texture.h"

namespace pal4::mods {
// One transaction per stage build. Pin one immutable VFS for every lookup;
// returned actors contain only decoded, owned data, never pointers into the host.
class SceneAssetLoader {
    std::shared_ptr<const portable::ResourceMount> mount_;
    std::size_t remaining_{64u<<20},expanded_{96u<<20},pixels_{64u<<20};

    std::vector<std::uint8_t> read(const std::string& path) {
        portable::MountedResource file;
        if (!mount_) {
            file=portable::gameResources.open(path);
            mount_=file.source;
        } else {
            file.source=mount_;
            file.path=path;
            if (!mount_->lookup(path.c_str(),file.size)) file={};
        }
        if (!file || !file.size) throw std::runtime_error("Missing local scene resource: "+path);
        auto bytes=file.bytes(std::min<std::size_t>(remaining_,32u<<20));
        remaining_-=bytes.size();
        return bytes;
    }
public:
    portable::Actor load(std::string_view owner,const SceneActor& spec) {
        const auto prefix=scene_assets::folder(owner,spec.model);
        auto actor=portable::ReadOriginalActor(read(prefix+"model.dff"),[&](std::string_view name) {
            auto path=prefix+scene_assets::texture(name);
            std::uint64_t length{};
            const bool dds=!mount_->lookup(path.c_str(),length);
            if(dds)path.replace(path.size()-3,3,"dds");
            auto image=portable::DecodeOriginalTexture(read(path),dds);
            if (image.rgba.size()>pixels_) throw std::length_error("Scene texture budget exceeded");
            pixels_-=image.rgba.size();
            if (pal4::LowMemoryMode()) portable::CompactSceneTexture(image,128);
            return image;
        });
        portable::PrepareActorTextureFiltering(actor);
        portable::PrepareActorGeometryFlags(actor);
        if (actor.dff_source && spec.clips.empty())return actor;
        if (!actor.dff_source || actor.dff_source->hierarchy.empty())
            throw std::runtime_error("Local scene actor requires HAnim: "+prefix);
        // Bind every referenced clip before publishing even the first frame.
        // Placeholder metadata keeps renderer copies small. Playback clocks are
        // per instance, while immutable tracks live exactly as long as the actor.
        std::map<std::string,std::shared_ptr<const portable::AnimationClip>,std::less<>> clips;
        for (const auto& cue:spec.clips) {
            if (clips.contains(cue.clip)) continue;
            const auto path=prefix+scene_assets::animation(cue.clip);
            portable::AnimationClip clip;
            try {
                auto bytes=read(path);
                scene_assets::unpack(bytes,actor.dff_source->hierarchy.size(),expanded_);
                clip=portable::ReadOriginalAnimation(bytes,cue.clip,actor.dff_source->hierarchy);
            }
            catch(const std::exception& e){throw std::runtime_error("Scene ANM "+path+": "+e.what());}
            actor.clips.push_back({cue.clip,0,{}});
            clips.emplace(cue.clip,std::make_shared<const portable::AnimationClip>(std::move(clip)));
        }
        actor.clip_loader=[data=std::move(clips)](std::string_view name) {
            const auto it=data.find(name);
            if (it==data.end()) throw std::runtime_error("Unregistered scene animation");
            return it->second;
        };
        return actor;
    }
};
}
