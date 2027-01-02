#pragma once
#include "core/base/frame_profile.h"
#include <ostream>

namespace pal4::portable::profile {
// Owner-thread work inside NPC playback only. The private interpolation
// worker never reads this scope; its waits are already frame events.
struct NpcAnimationProfile {
    unsigned prepared{},applied{},poses{},nodes{};
    std::size_t paletteWrites{};
    double addMs{},hierarchyMs{},extractMs{},paletteMs{},validateMs{};
};
inline thread_local NpcAnimationProfile* npcAnimation{};
struct NpcAnimationScope {
    NpcAnimationProfile* previous=npcAnimation;
    explicit NpcAnimationScope(NpcAnimationProfile& sample){npcAnimation=&sample;}
    NpcAnimationScope(const NpcAnimationScope&)=delete;
    NpcAnimationScope& operator=(const NpcAnimationScope&)=delete;
    ~NpcAnimationScope(){npcAnimation=previous;}
};
struct NpcAnimationTimer {
    NpcAnimationProfile* stats=npcAnimation;
    double start=stats?Now():0.;
    void Finish(double NpcAnimationProfile::*phase){
        if(!stats)return;
        const auto end=Now();
        (stats->*phase)+=end-start;
        start=end;
    }
};
// Only named chapter bodies are attributed. Do not fold world subsets,
// weapons or an unknown model into the totals of the last named body.
struct ActorModelProfile {
    struct Entry {
        std::array<char,32> model{};
        unsigned callbacks{},queued{},bodies{};
    };
    std::array<Entry,96> entries{};
    unsigned used{},callbacks{},queued{};
    Entry busiest{};
    unsigned mostQueued{};
    void Add(std::string_view model,unsigned calls,unsigned draws){
        if(!calls || model.empty() || model.size()>=busiest.model.size() ||
           model.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")!=model.npos)return;
        unsigned i=0;
        while(i<used && model!=entries[i].model.data())++i;
        if(i==used){
            if(used==entries.size())return;
            model.copy(entries[used++].model.data(),model.size());
        }
        auto& entry=entries[i];
        entry.callbacks+=calls;entry.queued+=draws;++entry.bodies;
        callbacks+=calls;queued+=draws;
        if(calls>busiest.callbacks)busiest={entry.model,calls,draws,1};
        if(entry.queued>entries[mostQueued].queued)mostQueued=i;
    }
};
// Owner-thread counters only. A Skin submission is a DrawMesh input, not a
// raster draw or an actor. Exact clip rejection is not depth occlusion.
struct ActorSubmissionStats {
    std::uint64_t frame{};
    unsigned npcSteps{},npcUpdates{},npcBodies{},npcTested{},npcAdmitted{},npcDrawn{};
    unsigned poses{},callbacks{},queued{},immediate{},paletteJobs{};
    unsigned skinInputs{},gpuInputs{},nativeInputs{},clipTests{},clipRejected{},gpuClipTests{},gpuRejected{};
    unsigned skinRuns{},runBatches{},runVertices{},runIndices{},runBones{};
    double runBuildMs{},runDrawMs{};
    double npcAnimationMs{},npcMs{},freezeMs{},callbackMs{},paletteWaitMs{},nativeMs{},fallbackMs{},clipMs{};
    ActorModelProfile models;
    NpcAnimationProfile animation;
    void Clip(bool gpu,bool rejected,double ms){
        ++clipTests;clipRejected+=rejected;clipMs+=ms;
        if(gpu){++gpuClipTests;gpuRejected+=rejected;}
    }
};
inline ActorSubmissionStats* ActorStats(){
    if(!active)return nullptr;
    static thread_local ActorSubmissionStats stats;
    if(stats.frame!=current.id){stats={};stats.frame=current.id;}
    return &stats;
}
inline void WriteActorSubmission(std::ostream& out,const Frame& frame){
    const auto* value=ActorStats();
    if(!value || value->frame!=frame.id)return;
    const auto& s=*value;
    // Queue events below the normal log threshold still matter in aggregate.
    double sort{},apply{},restore{},npcWait{};
    for(unsigned i=0;i<frame.count;++i){
        const auto& event=frame.events[i];
        const std::string_view name(event.name.data());
        if(name=="vulkan.queue.sort")sort+=event.duration_ms;
        else if(name=="vulkan.queue.pose_apply")apply+=event.duration_ms;
        else if(name=="vulkan.queue.pose_restore")restore+=event.duration_ms;
        else if(name=="npcs.interpolate_wait")npcWait+=event.duration_ms;
    }
    const auto& anim=s.animation;
    out<<" npc.steps="<<s.npcSteps<<" npc.updates="<<s.npcUpdates<<" npc.animation_ms="<<s.npcAnimationMs
       <<" npc.prepared="<<anim.prepared<<" npc.applied="<<anim.applied<<" npc.wait_ms="<<npcWait
       <<" npc.add_ms="<<anim.addMs<<" npc.poses="<<anim.poses<<" npc.nodes="<<anim.nodes
       <<" npc.hanim_ms="<<anim.hierarchyMs<<" npc.extract_ms="<<anim.extractMs
       <<" npc.palette_writes="<<anim.paletteWrites<<" npc.palette_ms="<<anim.paletteMs
       <<" npc.validate_ms="<<anim.validateMs
       <<" npc.bodies="<<s.npcBodies<<" npc.tested="<<s.npcTested
       <<" npc.admitted="<<s.npcAdmitted<<" npc.nonempty="<<s.npcDrawn<<" npc.body_ms="<<s.npcMs
       <<" actor.poses="<<s.poses<<" actor.freeze_ms="<<s.freezeMs
       <<" actor.callbacks="<<s.callbacks<<" actor.callback_ms="<<s.callbackMs
       <<" actor.cb_queued="<<s.queued<<" actor.cb_immediate="<<s.immediate
       <<" actor.palette_jobs="<<s.paletteJobs<<" actor.palette_wait_ms="<<s.paletteWaitMs
       <<" queue.sort_ms="<<sort<<" queue.pose_apply_ms="<<apply<<" queue.pose_restore_ms="<<restore
       <<" skin.inputs="<<s.skinInputs<<" skin.gpu_inputs="<<s.gpuInputs
       <<" skin.native_inputs="<<s.nativeInputs<<" skin.native_ms="<<s.nativeMs<<" skin.fallback_ms="<<s.fallbackMs
       <<" skin.clip_tests="<<s.clipTests<<" skin.clip_out="<<s.clipRejected
       <<" skin.gpu_clip_tests="<<s.gpuClipTests<<" skin.gpu_clip_out="<<s.gpuRejected
       <<" skin.clip_ms="<<s.clipMs<<" skin.past_clip="<<(s.skinInputs-s.clipRejected)
       <<" skin.runs="<<s.skinRuns<<" skin.run_batches="<<s.runBatches
       <<" skin.run_vertices="<<s.runVertices<<" skin.run_indices="<<s.runIndices<<" skin.run_bones="<<s.runBones
       <<" skin.run_build_ms="<<s.runBuildMs<<" skin.run_draw_ms="<<s.runDrawMs;
    const auto& models=s.models;
    out<<" actor.named_cb="<<models.callbacks<<" actor.named_q="<<models.queued;
    if(models.used)
        out<<" actor.body_model="<<models.busiest.model.data()<<" actor.body_cb="<<models.busiest.callbacks
           <<" actor.body_q="<<models.busiest.queued;
    const auto& top=models.entries[models.mostQueued];
    if(top.queued)
        out<<" actor.top_model="<<top.model.data()<<" actor.top_q="<<top.queued
           <<" actor.top_cb="<<top.callbacks<<" actor.top_bodies="<<top.bodies;
}
}
