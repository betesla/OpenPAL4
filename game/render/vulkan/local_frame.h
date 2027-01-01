#pragma once
#include "render/point_light.h"
#include "render/vulkan/directional_frame.h"

namespace pal4::vulkan {
class Host;
namespace local {
namespace points=pal4::portable::points;
// Only the real swapchain owner publishes a frame. Its submission slot
// owns the readback and fence, independently of the generic Host interface.
struct Active {const Host* owner{};DirectionalFrame* frame{};};
inline thread_local Active current;
inline void begin(const Host& h,DirectionalFrame& frame)noexcept{
    if(auto* p=points::live()){
        frame.light=p->device;
        current={&h,&frame};
    }else current={};
}
static inline const points::Packet* requested()noexcept{
#ifdef PAL4_VULKAN_DIRECTIONAL
    return points::current;
#else
    return nullptr;
#endif
}
static inline void prepare(const Host& h,DirectionalFrame& frame)noexcept{
#ifdef PAL4_VULKAN_DIRECTIONAL
    begin(h,frame);
#else
    (void)h;(void)frame;
#endif
}
inline void clear(const Host& h)noexcept{
    if(current.owner==&h)current={};
}
inline DirectionalFrame* get(const Host& h)noexcept{
    return current.owner==&h?current.frame:nullptr;
}
inline bool query(const Host& h)noexcept{
    auto* frame=get(h);
    return frame&&frame->light.mode==portable::DirectionalLight::Mode::query;
}
}
}
