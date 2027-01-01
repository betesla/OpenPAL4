#pragma once
#include "core/session/game_session.h"
#include "core/session/save.h"
#include "core/saves/game_save_snapshot.h"
#include "core/saves/layer_namespaces.h"
#include "core/mods/story_nodes.h"
#include <chrono>

namespace pal4::mods {
// Only the original cold chapter is captured. The marker in the signed
// owner's record resumes at a logical operation when that original entry
// runs again; a DAT never supplies a PC, function name or argument list.
struct StoryRecovery {
    using Clock=std::chrono::steady_clock;
    std::filesystem::path root;
    std::vector<std::byte> base;
    portable::RecoveryRuntime runtime{};
    std::uint64_t generation{};
    std::int32_t chapter{};
    Clock::time_point refresh{};
    bool retire{};
    void observe(portable::ChapterHost& h,const story::Nodes& nodes){
        if(!h.game || !h.arena || root.empty())return;
        if(generation!=h.scene_load_generation || chapter!=h.game_globals[0]){
            base.clear();refresh={};
        }
        if(Clock::now()<refresh)return;
        refresh=Clock::now()+std::chrono::milliseconds(250);
        if(!retire && std::none_of(nodes.entries.begin(),nodes.entries.end(),[&](const auto& n){
            if(std::any_of(n.conditions.begin(),n.conditions.end(),[&](const auto& condition){
                return condition.global==0 && !condition.matches(h.game_globals,[](int){return 0;});
            }))return false;
            return std::any_of(n.program.begin(),n.program.end(),[](const auto& step){
                return step.at("op")=="checkpoint" || step.contains("settlement");
            });
        }))return;
        auto candidate=portable::CaptureChapterAnchor(h);
        if(candidate.empty())return;
        base=std::move(candidate);
        runtime={h.game_random.Capture(),h.crt_random.Snapshot().state,h.game_camera->Pose().requested_distance};
        generation=h.scene_load_generation;chapter=h.game_globals[0];
        refresh=Clock::now()+std::chrono::seconds(3);
        if(!retire && h.trace.good())
            h.trace<<"story recovery armed chapter="<<chapter<<" baseBytes="<<base.size()<<'\n';
        if(retire){
            auto next=h.save_layers;
            publish(h,next,chapter);
            h.save_layers=std::move(next);retire=false;
            if(h.recovery)h.recovery->Checkpoint(h);
        }
    }
    void publish(portable::ChapterHost& h,portable::SaveLayers& next,std::int32_t story){
        if(base.empty() || story!=chapter || root.empty() || generation!=h.scene_load_generation){
            h.trace<<"story recovery deferred: no matching cold chapter"<<std::endl;
            return;
        }
        static std::uint64_t serial{};
        next=portable::AdvanceSaveLayers(next,"story-"+std::to_string(std::chrono::system_clock::now()
            .time_since_epoch().count())+"-"+std::to_string(++serial));
        const auto archive=portable::EncodeLayerArchive(next,base);
        if(!portable::PublishRecoveryArchive(root,archive,h.property_catalog,h.equipment_catalog,runtime))
            throw std::runtime_error("failed to publish cold story branch");
        // A background request inside a temporary room must keep this DAT,
        // never rotate an older fallback over the durable checkpoint.
        if(h.recovery)h.recovery->Reset();
        h.trace<<"story recovery published snapshot="<<next.snapshot<<" chapter="<<story
               <<" baseBytes="<<base.size()<<std::endl;
    }
};
}
