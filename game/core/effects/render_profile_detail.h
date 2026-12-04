#pragma once
#include "core/base/frame_profile.h"

namespace pal4::portable::profile {
// Opt-in CPU attribution, independent of ordinary frame/draw recording.
// Repeated calls share one event per category per frame, never one per Atomic.
inline std::atomic<bool> render_detail_enabled{false};
enum class RenderDetail : unsigned {
    cull, material, pipeline, vertex, uniforms, draw, state,
    blend_equation, effect_validate, effect_convert, count
};
inline constexpr const char* render_detail_names[]{
    "aggregate.native.cull", "aggregate.native.material", "aggregate.pipeline.total",
    "aggregate.pipeline.vertex", "aggregate.pipeline.uniforms", "aggregate.pipeline.draw",
    "aggregate.render_state", "aggregate.blend_equation",
    "aggregate.effect.validate", "aggregate.effect.convert"};
inline void AddRenderDetail(RenderDetail category,double start,double duration) {
    if(!active)return;
    struct Slots {
        std::uint64_t frame{};
        std::array<unsigned,static_cast<unsigned>(RenderDetail::count)> indices{};
    };
    static thread_local Slots slots;
    if(slots.frame!=current.id){slots.frame=current.id;slots.indices.fill(512);}
    const auto kind=static_cast<unsigned>(category);
    auto& index=slots.indices.at(kind);
    if(index==512){
        if(current.count==current.events.size()){++current.dropped;return;}
        index=current.count++;
        auto& event=current.events[index];
        const std::string_view name(render_detail_names[kind]);
        name.copy(event.name.data(),name.size());event.name[name.size()]=0;
        event.start_ms=start-current.start_ms;event.depth=0;
    }
    current.events[index].duration_ms+=duration;
}
class RenderDetailScope {
public:
    explicit RenderDetailScope(RenderDetail category):category_(category),
        enabled_(active&&render_detail_enabled.load(std::memory_order_relaxed)) {
        if(enabled_)start_=Now();
    }
    RenderDetailScope(const RenderDetailScope&)=delete;
    RenderDetailScope& operator=(const RenderDetailScope&)=delete;
    ~RenderDetailScope(){if(enabled_)AddRenderDetail(category_,start_,Now()-start_);}
private:
    RenderDetail category_;bool enabled_;double start_{};
};
}
