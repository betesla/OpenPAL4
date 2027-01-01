#pragma once
#include "render/directional_light.h"
#include <memory>
namespace pal4::vulkan {
// Same-thread key published only for an explicitly requested visual capture.
struct AuditFrameKey { unsigned serial{},frame{}; };
inline thread_local AuditFrameKey auditRequest{},auditFrameKey{};
namespace queryaudit {struct Mapping;}
struct DirectionalReadback {
    virtual ~DirectionalReadback()=default;
    void (*queryCapture)(DirectionalReadback&,const queryaudit::Mapping*)noexcept{};
    virtual void actorPrefix(std::uint32_t)noexcept{}
    virtual void complete()noexcept=0;
};
struct DirectionalFrame {
    portable::DirectionalLight light{};
    std::shared_ptr<DirectionalReadback> report,bounce;
    bool submitted{},writes{};
    void retire()noexcept{
        if(report && submitted)report->complete();
        if(bounce && submitted)bounce->complete();
        bounce.reset();report.reset();submitted=writes=false;
    }
};
// Distinct from receiver eligibility: even an observed/callback BSP batch
// belongs to the immutable BLAS and must not be collected a second time.
inline thread_local bool staticBspDraw{};
struct StaticBspDraw {
    bool prior;
    explicit StaticBspDraw(bool bsp):prior(staticBspDraw){staticBspDraw=bsp;}
    ~StaticBspDraw(){staticBspDraw=prior;}
};
inline thread_local bool directionalReceiver{};
struct BspReceiver {
    bool prior;
    explicit BspReceiver(bool enabled):prior(directionalReceiver){directionalReceiver=enabled;}
    ~BspReceiver(){directionalReceiver=prior;}
};
}
