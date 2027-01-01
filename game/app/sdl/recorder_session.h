#pragma once
#include <filesystem>
#include <memory>
#include "vulkan_frame_capture.h"

namespace pal4::sdl_game::recording {
class Session {
public:
    Session(vulkan::Host&,portable::RenderDevice&,const std::filesystem::path& user);
    ~Session();
    void tick(bool allowed) noexcept;
    void stop() noexcept;
    void capture(bool cleanPhase=false) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
