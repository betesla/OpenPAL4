#include "render/librw/librw_backend.h"
#include "render/librw/librw_sdl_device.h"
#include "backend_factory.h"
namespace pal4::graphics {
std::unique_ptr<portable::RenderBackend> CreateLibrwSdlBackend(
    SDL_Window* window,SDL_GLContext context,std::string& error,LibrwBackendOptions options){
    auto device=std::make_shared<LibrwSdlDevice>();
    if(!device->initializeBorrowed(window,context,error))return {};
    return MakeLibrwBackend(std::move(device),error,options);
}
std::unique_ptr<portable::RenderBackend> CreateOffscreenLibrwBackend(std::string& error,LibrwBackendOptions options){
    auto device=std::make_shared<LibrwSdlDevice>();
    if(!device->initialize(error))return {};
    return MakeLibrwBackend(std::move(device),error,options);
}
}
