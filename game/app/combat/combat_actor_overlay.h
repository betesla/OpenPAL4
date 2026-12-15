#pragma once
#include <functional>
namespace pal4 {class IUiTextImageOverlayRuntime;class IAnimationEventQueueActivityRuntime;}
namespace pal4::sdl_game {
class ICombatActorOverlay {
public:
    virtual ~ICombatActorOverlay()=default;
    virtual pal4::IUiTextImageOverlayRuntime& Overlay()=0;
    virtual pal4::IAnimationEventQueueActivityRuntime& Activities()=0;
    virtual void Render(const std::function<void()>&)=0;
    virtual bool RequiresDeviceResume()const noexcept=0;
};
}
