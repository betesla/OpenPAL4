#include "librw_backend.h"
#ifdef LIBRW_HOST
#include "render/librw/librw_host_backend.h"
#else
#include "render/librw/librw_backend.h"
#endif

namespace pal4::sdl_game {
std::unique_ptr<portable::RenderBackend> CreateSdlLibrwBackend(
    SDL_Window* window,SDL_GLContext context,std::string& error) {
    if(!window || !context || SDL_GL_GetCurrentWindow()!=window ||
       SDL_GL_GetCurrentContext()!=context || !(SDL_GetWindowFlags(window)&SDL_WINDOW_OPENGL)) {
        error="librw SDL composition requires the caller's current window/context";
        return {};
    }
#ifdef LIBRW_HOST
    int profile{},major{},minor{};
    if(SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,&profile) ||
       SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,&major) ||
       SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,&minor)) {
        error=std::string("librw SDL context attributes: ")+SDL_GetError();return {};
    }
    graphics::HostGlContext host;
    // Use the actual native context identity, not a stack-owned descriptor.
    // Leased resources can outlive this factory and the RenderBackend facade.
    host.user=context;
    host.isCurrent=[](void* expected){return SDL_GL_GetCurrentContext()==expected && SDL_GL_GetCurrentWindow()!=nullptr;};
    host.getProcAddress=SDL_GL_GetProcAddress;
    host.drawableSize=[](void*,int* width,int* height){SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(),width,height);};
    host.gles=profile==SDL_GL_CONTEXT_PROFILE_ES;host.version=major*10+minor;
    const auto* driver=SDL_GetCurrentVideoDriver();host.driver=driver?driver:"SDL";
    return graphics::CreateLibrwHostBackend(host,error);
#else
    return graphics::CreateLibrwSdlBackend(window,context,error);
#endif
}
}
