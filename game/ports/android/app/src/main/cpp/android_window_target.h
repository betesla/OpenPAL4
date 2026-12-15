#pragma once
#include <GLES3/gl3.h>

namespace pal4::android {
// GLSurfaceView owns EGL presentation and its window is framebuffer0. Blocking
// scene preparation may leave an auxiliary librw FBO bound. Establish the host
// destination after that work, before SceneMultisample borrows the current target.
// Keep this Android boundary outside generic offscreen/nested render owners.
inline void EstablishWindowFramebuffer(){glBindFramebuffer(GL_FRAMEBUFFER,0);}
}
