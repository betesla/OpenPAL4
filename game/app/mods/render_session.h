#pragma once
#include <filesystem>
#include <cstdint>
#include <string>
namespace pal4::vulkan {class SdlPlayerPlatform;}
namespace pal4::sdl_game {struct LaunchOptions;}
namespace pal4::mods {
class RenderSession {
public:
    explicit RenderSession(const std::filesystem::path& privateRoot);
    ~RenderSession();
    RenderSession(const RenderSession&)=delete;
    RenderSession& operator=(const RenderSession&)=delete;
    [[nodiscard]] const std::string& Diagnostic() const noexcept { return diagnostic_; }
private:
    bool active_{};
    std::string diagnostic_;
};
int ReviewScene(vulkan::SdlPlayerPlatform&,const sdl_game::LaunchOptions&);
}
