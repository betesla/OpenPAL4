#pragma once
#include "core/base/frame_profile.h"
#ifdef __SWITCH__
namespace pal4::portable::profile {
// Cumulative on the render thread; a queue snapshots the differences once.
inline thread_local double actor_pose_apply_ms{},actor_pose_restore_ms{},actor_skin_ms{};
inline void QueueAggregate(const char* name,double duration) {
    if(!active || duration<=0)return;
    if(current.count==current.events.size()){++current.dropped;return;}
    auto& event=current.events[current.count++];
    const std::string_view label(name);
    label.copy(event.name.data(),std::min(label.size(),event.name.size()-1));
    event.start_ms=Now()-current.start_ms-duration;event.duration_ms=duration;event.depth=depth;
}
}
#endif
