#pragma once

#include "lighting.h"
#include <memory>
#include <optional>
#include <array>
#include <cstdint>
#include <span>
#include <vulkan/vulkan.h>

namespace pal4::portable {
class RenderDevice;
}
namespace pal4::vulkan {
class Host;
}

namespace pal4::vulkan::landscape {
struct Draw;
class Upload;
enum class Pass : unsigned { color, reflection, sunlight, resolve, flow, cameraDepth, probes, canopy, count };

struct EnvironmentViews {
    VkImageView sunlight, canopy, probes, reflection;
};

// Borrows the host, uploaded resources and immutable package draw list.
// Construct between frames; destroy after the last submission has retired.
class Pipeline {
public:
    Pipeline(Host&, const Upload&, std::span<const Draw> draws, EnvironmentViews,
             std::optional<std::array<std::uint32_t,2>> detail);
    ~Pipeline();
    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;

    // Record into the caller's active game render pass; no submit or wait.
    void Record(portable::RenderDevice&, float seconds, Pass, Lighting, bool clearGrade = false);
    void BindSceneColor(VkImageView depth, VkImageView bed, VkImageView scene);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::vulkan::landscape
