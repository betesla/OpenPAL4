#pragma once
#include "vulkan_render_device.h"
#include <vector>
#include <memory>
#include <stdexcept>
namespace pal4::vulkan {
// All compatible host-visible memory types exhausted by recoverable OOM.
class FrameCaptureAllocationError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
// Completes/presents the current swapchain frame and returns the 4:3 canvas at
// the requested output size as top-down RGBA. Intended for terminal frame capture.
std::vector<std::uint8_t> CaptureAndPresent(Host&,portable::RenderDevice&,int width,int height);
class PendingFrameCapture final {
public:
    PendingFrameCapture(Host&,portable::RenderDevice&,int width,int height);
    ~PendingFrameCapture();
    // Reuse only after the submission that wrote this capture has completed.
    bool PrepareReuse(portable::RenderDevice&);
    // Optional Switch scene-only path. A recoverable image allocation failure
    // leaves the original buffer usable. Always retain at native size.
    bool TryEnableSceneImage();
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
    // Checks backing compatibility only, not whether its submission retired.
    bool SceneImageReady() const noexcept;
#endif
    void Record(bool resumeAttachments=false);
    std::vector<std::uint8_t> Complete();
    // Fence must follow the submission containing Record() on the same queue.
    std::vector<std::uint8_t> ReadSubmitted(VkFence fence);
private:
    std::vector<std::uint8_t> ReadPixels();
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
