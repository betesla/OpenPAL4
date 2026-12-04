#pragma once
#include "render/librw/librw_device.h"
namespace pal4::graphics {
// SDL platform composition only. Shared GPU/frame behavior is in LibrwDevice.
class LibrwSdlDevice final:public LibrwDevice {
public:
    ~LibrwSdlDevice() override;
    bool initialize(std::string& error);
    bool initializeBorrowed(SDL_Window*,SDL_GLContext,std::string& error);
private:
    bool initializeContext(std::string&,SDL_Window*,SDL_GLContext);
    SDL_Window* window_{};
};
}
