#include "core/effects/scene_render_queue.h"
#ifdef __SWITCH__
#include "core/base/queue_profile.h"
#endif
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
void SceneRenderQueue::KeepAlive(std::shared_ptr<void> resource){
    if(flushing_ || !resource)throw std::logic_error("invalid scene resource lease");
    leases_.push_back(std::move(resource));
}
void SceneRenderQueue::Enqueue(float distance,std::function<void()> draw,RunScope scope){
    Append(distance,{std::move(draw),scope});
}
void SceneRenderQueue::Append(float distance,Command command){
    if(flushing_ || !std::visit([](const auto& f){return bool(f);},command.draw) || !std::isfinite(distance) || distance<0)
        throw std::logic_error("invalid deferred scene submission");
    const auto id=static_cast<std::uint32_t>(commands_.size());
    commands_.push_back(std::move(command));
    try{entries_.push_back({id,distance});}catch(...){commands_.pop_back();throw;}
}
void SceneRenderQueue::Flush(){
    if(flushing_)throw std::logic_error("scene queue flush reentered");
#ifdef __SWITCH__
    const bool profiling=profile::active;
    const auto start=profiling?profile::Now():0.0;
    const auto applyBefore=profile::actor_pose_apply_ms,restoreBefore=profile::actor_pose_restore_ms,skinBefore=profile::actor_skin_ms;
#endif
    // Entries are consumed exactly once. Sort the IDs in their existing
    // storage instead of allocating a sorted copy and a second ID vector.
    SortGeometryQueueEntries(entries_);
#ifdef __SWITCH__
    if(profiling)profile::QueueAggregate("vulkan.queue.sort",profile::Now()-start);
#endif
    // Keep the queue visibly drained inside callbacks. Return empty storage
    // even on exceptions; never retain captured actors between frames.
    std::vector<Command> commands;
    commands.swap(commands_);
    flushing_=true;
    struct Restore {
        SceneRenderQueue& queue;
        std::vector<Command>& commands;
        ~Restore(){
            commands.clear();
            commands.swap(queue.commands_);
            queue.entries_.clear();
            queue.flushing_=false;
        }
    } restore{*this,commands};
    const auto command=[&](std::size_t i)->const Command&{return commands.at(entries_[i].id);};
    for(std::size_t i=0;i<entries_.size();){
        const auto& first=command(i++);
        if(!first.scope || i==entries_.size() || command(i).scope!=first.scope){
            first.Execute();continue;
        }
        first.scope([&]{
            first.Execute();
            do{command(i++).Execute();}
            while(i<entries_.size() && command(i).scope==first.scope);
        });
    }
#ifdef __SWITCH__
    if(profiling){
        profile::QueueAggregate("vulkan.queue.pose_apply",profile::actor_pose_apply_ms-applyBefore);
        profile::QueueAggregate("vulkan.queue.pose_restore",profile::actor_pose_restore_ms-restoreBefore);
        profile::QueueAggregate("vulkan.queue.skin",profile::actor_skin_ms-skinBefore);
    }
#endif
}
void SceneRenderQueue::Clear(){
    if(flushing_)throw std::logic_error("scene queue cleared from a draw callback");
    entries_.clear();commands_.clear();leases_.clear();
}
}
