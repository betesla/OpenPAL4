#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>

namespace pal4::vulkan {
class Host;
}

namespace pal4::vulkan::landscape {
struct Package;

// Construct between frames, with exclusive access to the idle host queue.
// The CPU package may be released on return. Retire after Host::WaitIdle()
// and before the host; the handles below are borrowed by the draw pipeline.
class Upload {
public:
    Upload(Host&, const Package&);
    ~Upload();
    Upload(const Upload&) = delete;
    Upload& operator=(const Upload&) = delete;

    VkBuffer vertices() const noexcept;
    VkBuffer indices() const noexcept;
    VkSampler sampler() const noexcept;
    VkImageView texture(std::uint32_t index) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::vulkan::landscape
