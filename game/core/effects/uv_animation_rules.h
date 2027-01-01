#pragma once
#include "core/mods/rule.h"
#include "core/effects/uv_animation.h"
#include <atomic>
#include <cstdint>
#include <limits>
#include <map>

namespace pal4::portable::uv_rules {
inline constexpr std::string_view api="pal4.rules.animation";

struct Policy {
    std::uint32_t mask{};
    float speed{1.f},phase{};
    bool dynamic{};
};

// An instance number only correlates decisions. It is neither an address nor
// an authority to release another playback or to mutate its backing asset.
struct Plan {
    std::uint32_t asset{},instance{};
    std::vector<Policy> playback;
    static Plan Bind(std::vector<UvAnimationSlots>& slots,const std::vector<std::string>& names,
                     const std::map<std::string,std::size_t>& resolved,
                     std::span<const std::uint8_t> bytes) {
        Plan plan;
        if(!mods::rules::bound(api))return plan;
        static std::atomic<std::uint32_t> serial{};
        plan.instance=serial.fetch_add(1,std::memory_order_relaxed)+1;
        plan.asset=2166136261u;
        for(const auto byte:bytes)plan.asset=(plan.asset^byte)*16777619u;
        plan.playback.resize(slots.size());
        for(std::size_t index=0;index<slots.size();++index) {
            auto& policy=plan.playback[index];
            for(unsigned s=0;s<slots[index].size();++s) {
                auto& name=slots[index][s];
                if(name.empty())continue;
                const auto original=resolved.at(name);
                double clip=static_cast<double>(original);
                if(mods::rules::decide(api,"uvBind",
                    {{"asset",plan.asset},{"instance",plan.instance},{"material",index},
                     {"slot",s},{"clip",original},{"count",names.size()}},
                    {{"clip",clip,-1,static_cast<double>(names.size()-1),true}})) {
                    if(clip<0){name.clear();continue;}
                    const auto selected=static_cast<std::size_t>(clip);
                    if(selected!=original)name=names.at(selected);
                }
                policy.mask|=1u<<s;
            }
            if(!policy.mask)continue;
            double speed=1,phase=0,dynamic=0;
            if(mods::rules::decide(api,"uvPlay",
                {{"asset",plan.asset},{"instance",plan.instance},{"material",index},{"mask",policy.mask}},
                {{"speed",speed,0,16},{"phase",phase,0,1},{"dynamic",dynamic,0,1,true}})) {
                policy.speed=static_cast<float>(speed);
                policy.phase=static_cast<float>(phase);
                policy.dynamic=dynamic!=0;
            }
        }
        return plan;
    }

    float Step(std::size_t index,float elapsed,float time,float duration)const {
        if(playback.empty())return elapsed;
        const auto& policy=playback[index];
        double step=double(elapsed)*policy.speed;
        if(policy.dynamic)
            mods::rules::decide(api,"uvAdvance",
                {{"asset",asset},{"instance",instance},{"material",index},{"mask",policy.mask},
                 {"time",time},{"duration",duration},{"elapsed",elapsed},{"speed",policy.speed}},
                {{"elapsed",step,0}});
        return step>std::numeric_limits<float>::max()?elapsed:static_cast<float>(step);
    }
};
} // namespace pal4::portable::uv_rules
