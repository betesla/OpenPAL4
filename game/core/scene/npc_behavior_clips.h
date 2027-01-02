#pragma once

#include "core/characters/monster_behavior_definition.h"
#include "core/characters/original_animation.h"
#include <algorithm>
#include <array>
#include <exception>

namespace pal4::portable::detail {

// One arena, not a model-name cache. Hold immutable ANMs in their original
// weak stores; never retain the playback, its AMF messages, or a live pose.
class NpcBehaviorClips {
    static constexpr std::size_t memberLimit=256u*1024;
    std::array<std::shared_ptr<const AnimationClip>,32> clips_{};
    std::size_t count_{},reads_{},remaining_=8u*1024*1024;

    void Pin(std::shared_ptr<const AnimationClip> clip){
        if(!clip || !clip->original_bytes || clip->original_bytes->size()>memberLimit ||
           count_==clips_.size() || std::find(clips_.begin(),clips_.end(),clip)!=clips_.end())return;
        const auto bytes=OriginalClipStorageBytes(*clip);
        if(bytes>remaining_)return;
        remaining_-=bytes;
        clips_[count_++]=std::move(clip);
    }
public:
    void Prepare(const Actor& actor,bool active,std::string_view current,const MonsterBehaviorGroup& group){
        if(!active || group.choices.empty() || count_==clips_.size())return;
        const auto* load=actor.clip_loader.target<OriginalAnimationLoader>();
        if(!load || !load->store)return;
        const auto has=[&](std::string_view name){
            return std::any_of(actor.clips.begin(),actor.clips.end(),[&](const auto& c){return c.name==name;});
        };
        // SaveNpcPath returns to C01 (Z01 fallback). Ignore actors staged
        // for another action, and never predict a random branch: all choices
        // must request the same RestoreNpcPath animation.
        const auto stand=has("C01") ? "C01" : "Z01";
        if(current!=stand)return;
        const auto all=[&](auto matches){
            return std::all_of(group.choices.begin(),group.choices.end(),
                [&](const auto& c){return matches(c.class_id);});
        };
        std::string_view next;
        if(all([](int k){return k==0 || k==3;}))next=has("C02") ? "C02" : "Z02";
        else if(all([](int k){return k==2;}))next="C13";
        else return;
        if(!has(next))return;
        auto& store=*load->store;
        try{
            // A package index check bounds the cold read before decoding.
            // An ordinary callback or replacement without this contract is
            // left alone, including the currently resident standing clip.
            if(!store.CanWarm(next,std::min(memberLimit,remaining_)))return;
            Pin(store.Resident(stand));
            if(count_==clips_.size() || !remaining_)return;
            if(auto ready=store.Resident(next))Pin(std::move(ready));
            else if(reads_<16){++reads_;Pin(store.Get(next));}
        }catch(const std::exception&){
            // A speculative failure never rejects scene entry. Normal action
            // selection still performs the original load and validation.
        }
    }
};

} // namespace pal4::portable::detail
