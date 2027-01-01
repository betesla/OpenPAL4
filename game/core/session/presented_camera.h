#pragma once
#include "core/effects/render_device.h"

namespace pal4::portable {
// Opt-in one-shot observation on the render thread. Never call a game camera
// getter for inspection: that would re-run guest hooks just to collect evidence.
struct PresentedCamera {
    RenderCamera camera{};
    bool armed{}, observed{}, stage{};
};
inline thread_local PresentedCamera presentedCamera;
inline void ObservePresentedCamera(const RenderCamera& camera,bool stage) {
#ifdef PAL4_MOD_COMBAT
    if(presentedCamera.armed)presentedCamera={camera,false,true,stage};
#else
    (void)camera;
    (void)stage;
#endif
}
}
