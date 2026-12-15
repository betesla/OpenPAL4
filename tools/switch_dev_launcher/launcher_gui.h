#pragma once
#include <switch.h>
#include <lvgl.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::dev {
enum class GuiAction { None, Vulkan, Update, Usb, Exit };
class LauncherGui {
public:
    LauncherGui();
    ~LauncherGui();
    LauncherGui(const LauncherGui&)=delete;
    LauncherGui& operator=(const LauncherGui&)=delete;

    bool Available() const {return display_!=nullptr;}
    GuiAction Input(u64 buttons);
    void Update();
    void Status(std::string_view message);

private:
    void Draw();
    static void Flush(lv_display_t*,const lv_area_t*,uint8_t*);
    static constexpr int width=1280,height=720;
    Framebuffer framebuffer_{};
    lv_display_t* display_{};
    lv_obj_t* status_label_{};
    std::vector<std::uint16_t> pixels_;
    std::size_t focus_{};
    std::string message_;
    bool initialized_{};
};
}
