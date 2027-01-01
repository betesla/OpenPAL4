#pragma once
#include <memory>

namespace pal4::vulkan {
class Host;
class PostDevice {
public:
    PostDevice();
    ~PostDevice();
    void record(Host& host) noexcept;
    void release() noexcept;
private:
    struct State;
    std::unique_ptr<State> active_;
    unsigned long long revision_{};
};
}
