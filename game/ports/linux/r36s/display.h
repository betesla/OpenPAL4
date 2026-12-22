#pragma once
#include <memory>
namespace pal4::vulkan {
class Display {
public:
    Display();
    ~Display();
    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;
    void Present(const void* pixels, bool rgba);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
