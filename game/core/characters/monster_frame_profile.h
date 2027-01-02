#pragma once
#include "core/base/frame_profile.h"
#include <iterator>

namespace pal4::portable::detail {
// One aggregate per frame and category, including all simulation substeps.
// The motion total includes resource, animation and collision callbacks.
enum class MonsterMetric : unsigned {pose,transform,replace,motion,resource,animation,collision,count};
class MonsterTimer {
    MonsterMetric metric_;
    bool active_=profile::active;
    double start_=active_?profile::Now():0.;
    static void Record(MonsterMetric metric,double start,double duration){
        using namespace profile;
        static constexpr std::string_view names[]{
            "monsters.sync.pose","monsters.sync.transform","monsters.sync.replace",
            "monsters.motion.total","monsters.motion.resource","monsters.motion.animation","monsters.motion.collision"};
        static_assert(std::size(names)==static_cast<unsigned>(MonsterMetric::count));
        struct Slots {std::uint64_t frame{};std::array<unsigned,std::size(names)> indices{};};
        static thread_local Slots slots;
        const auto missing=current.events.size();
        if(slots.frame!=current.id){slots.frame=current.id;slots.indices.fill(static_cast<unsigned>(missing));}
        auto& index=slots.indices[static_cast<unsigned>(metric)];
        if(index==missing){
            if(current.count==missing){++current.dropped;return;}
            index=current.count++;
            auto& event=current.events[index];
            const auto name=names[static_cast<unsigned>(metric)];
            name.copy(event.name.data(),name.size());event.name[name.size()]=0;
            event.start_ms=start-current.start_ms;event.depth=0;
        }
        current.events[index].duration_ms+=duration;
    }
public:
    explicit MonsterTimer(MonsterMetric metric):metric_(metric){}
    MonsterTimer(const MonsterTimer&)=delete;
    MonsterTimer& operator=(const MonsterTimer&)=delete;
    ~MonsterTimer(){if(active_)Record(metric_,start_,profile::Now()-start_);}
};
}
