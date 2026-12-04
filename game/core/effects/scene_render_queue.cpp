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
void SceneRenderQueue::Enqueue(float distance,std::function<void()> draw){
    if(flushing_ || !draw || !std::isfinite(distance) || distance<0)
        throw std::logic_error("invalid deferred scene submission");
    const auto id=static_cast<std::uint32_t>(commands_.size());
    commands_.push_back(std::move(draw));
    try{entries_.push_back({id,distance});}catch(...){commands_.pop_back();throw;}
}
void SceneRenderQueue::Flush(){
    if(flushing_)throw std::logic_error("scene queue flush reentered");
#ifdef __SWITCH__
    const bool profiling=profile::active;
    const auto start=profiling?profile::Now():0.0;
    const auto applyBefore=profile::actor_pose_apply_ms,restoreBefore=profile::actor_pose_restore_ms,skinBefore=profile::actor_skin_ms;
#endif
    const auto order=OriginalGeometryQueueOrder(entries_);
#ifdef __SWITCH__
    if(profiling)profile::QueueAggregate("vulkan.queue.sort",profile::Now()-start);
#endif
    auto commands=std::move(commands_);entries_.clear();flushing_=true;
    struct Restore {bool& value;~Restore(){value=false;}} restore{flushing_};
    for(auto id:order)commands.at(id)();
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
