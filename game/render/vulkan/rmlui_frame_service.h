#pragma once
#include "../../app/sdl/ui_frame_service.h"
#include "rmlui_vulkan_host.h"
namespace pal4::vulkan {
class RmlUiFrameService final : public sdl_game::UiFrameService {
public:
    explicit RmlUiFrameService(RmlVulkanHost& host):host_(host){}
    void Draw(const std::function<void()>& draw) override {host_.Draw(draw);}
    bool DrawInsideScene()const noexcept override{return true;}
private:
    RmlVulkanHost& host_;
};
}
