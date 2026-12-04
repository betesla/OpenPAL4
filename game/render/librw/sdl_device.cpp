#include "render/librw/librw_sdl_device.h"
#include <cstring>
namespace pal4::graphics {
namespace {
bool fail(std::string& error,const std::string& message){error=message;return false;}
// Check the requested SDL driver and a real GL context before allocating the
// Engine. Device-system failures are also propagated by the patched library.
// Never substitute a visible desktop window for a requested offscreen host.
bool preflight(std::string& error) {
    const char* requested = SDL_getenv("SDL_VIDEODRIVER");
    if (!requested || std::strcmp(requested, "offscreen") != 0)
        return fail(error, "SDL_VIDEODRIVER must be explicitly set to offscreen");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0)
        return fail(error, std::string("offscreen SDL initialization: ") + SDL_GetError());
    const char* actual = SDL_GetCurrentVideoDriver();
    if (!actual || std::strcmp(actual, "offscreen") != 0) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return fail(error, "SDL selected a driver other than offscreen");
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    SDL_Window* window = SDL_CreateWindow("PAL4 GL3 offscreen preflight", 0, 0,
        LibrwSdlDevice::Width, LibrwSdlDevice::Height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    std::string failure;
    if (!context) failure = std::string("offscreen OpenGL 3.3 preflight: ") + SDL_GetError();
    if (context) SDL_GL_DeleteContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    if (!failure.empty()) return fail(error, failure);
    return true;
}
}
LibrwSdlDevice::~LibrwSdlDevice(){shutdown();}
bool LibrwSdlDevice::initialize(std::string& error){return initializeContext(error,nullptr,nullptr);}
bool LibrwSdlDevice::initializeBorrowed(SDL_Window* window,SDL_GLContext context,std::string& error){
    if(!window||!context)return fail(error,"borrowed window and context must both be supplied");
    return initializeContext(error,window,context);
}
bool LibrwSdlDevice::initializeContext(std::string& error,SDL_Window* borrowedWindow,SDL_GLContext borrowedContext){
    if(rw::Engine::state!=rw::Engine::Dead)return fail(error,"SDL device requires an unused librw engine");
    if(borrowedWindow){
        if(SDL_GL_GetCurrentWindow()!=borrowedWindow || SDL_GL_GetCurrentContext()!=borrowedContext ||
           !(SDL_GetWindowFlags(borrowedWindow)&SDL_WINDOW_OPENGL))return fail(error,"borrowed SDL context must already be current");
    }else if(!preflight(error))return false;
    // The shared core validates a borrowed context before Engine::open. Bind
    // that already-existing host window now, before the validator can run.
    window_=borrowedWindow;
    rw::EngineOpenParams params{};params.window=&window_;params.borrowedWindow=borrowedWindow;
    params.borrowedContext=borrowedContext;params.fullscreen=0;params.width=Width;params.height=Height;
    params.windowtitle="PAL4 librw GL3 offscreen probe";
    const std::string driver=borrowedWindow?SDL_GetCurrentVideoDriver():"offscreen";
    return initializeEngine(params,borrowedWindow!=nullptr,driver,[this,borrowedWindow,borrowedContext]{
        const char* actual=SDL_GetCurrentVideoDriver();
        return window_ && actual && SDL_GL_GetCurrentWindow()==window_ && SDL_GL_GetCurrentContext() &&
               (borrowedWindow?(window_==borrowedWindow && SDL_GL_GetCurrentContext()==borrowedContext):std::strcmp(actual,"offscreen")==0);
    },error);
}
}
