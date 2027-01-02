#pragma once
#include "core/effects/render_device.h"
#include "vulkan_host.h"
#include <memory>
#include <functional>
#include <vector>

namespace pal4::vulkan {
class VulkanRenderTexture;
// The returned device borrows Host. Unsupported auxiliary passes fail
// explicitly until they have actual Vulkan implementations.
std::unique_ptr<portable::RenderDevice> CreateRenderDevice(Host&);
// Applied at the next main frame. All sizing and input APIs remain in display pixels.
void ConfigureRenderScale(portable::RenderDevice&,unsigned percent,
                          std::function<void(unsigned,VkExtent2D,VkExtent2D)> report={});
// Finish the reduced main scene once, before drawing native-resolution UI.
void BeginNativeUi(portable::RenderDevice&);
// Set once before drawing. The callback receives the supported 2x/4x bitmask
// and actual sample count (1 when off) whenever the main target is rebuilt.
void ConfigureMainSamples(portable::RenderDevice&,unsigned requested,
                          std::function<void(unsigned,unsigned)> report);
VkSampleCountFlagBits ActiveSampleCount(portable::RenderDevice&);
// Borrowed, frame-scoped render pass. Throws for foreign/inactive devices.
VkRenderPass ActiveRenderPass(portable::RenderDevice&);
// [PAL4_OHOS 启用] 启动阶段全量管线预热需要提前创建的渲染通道描述。
struct WarmupRenderPass {
    VkRenderPass pass{};
    VkSampleCountFlagBits samples{VK_SAMPLE_COUNT_1_BIT};
    bool shadowMask{false}; // 该通道是否使用阴影 specialization 变体
};
// 主动创建主/离屏、clear/load 的全部渲染通道组合并缓存，避免进入新场景时
// 首次绘制才同步创建通道与管线。仅在帧内调用（需已建立主附件）。
std::vector<WarmupRenderPass> PrimeWarmupRenderPasses(portable::RenderDevice&);
std::array<VkFormat,2> ActiveAttachmentFormats(portable::RenderDevice&);
VkExtent2D ActiveExtent(portable::RenderDevice&);
// Borrow a scissored section of the existing frame, with its own depth
// clear and camera. The callback draws geometry only (no new game frame).
bool DrawInset(portable::RenderDevice&,const portable::RenderCamera&,
               std::array<float,4> rect,const std::function<void()>&);
VkRect2D ActiveViewport(portable::RenderDevice&);
// Read one live state per raster call, not once per frame: a material callback
// may have selected another pass or changed the camera or fog in between.
struct AtomicRasterState {
    VkRect2D viewport;
    portable::RenderFogRuntimeState fog;
    int fogMode;
};
AtomicRasterState ReadAtomicRasterState(portable::RenderDevice&,bool ui);
// CPU projection metadata is available between frames; GPU frame accessors
// above remain strictly active-frame-only.
VkRect2D ProjectionViewport(portable::RenderDevice&);
void SetMainAspect4x3(portable::RenderDevice&,bool enabled);
bool IsFrameActive(portable::RenderDevice&);
// Read-only snapshot of the ambient light already installed for this frame.
std::array<float,4> CurrentAmbientLight(portable::RenderDevice&);
bool CurrentCameraPerspective(portable::RenderDevice&);
portable::RenderTexture* SelectedRenderTarget(portable::RenderDevice&);
bool IsShadowMaskPass(portable::RenderDevice&);
bool IsMainColorPass(portable::RenderDevice&);
bool IsActiveTarget(portable::RenderDevice&,const VulkanRenderTexture&);
using ShadowProjectionDraw=std::function<portable::ShadowProjectionStats(
    const VulkanRenderTexture&,const portable::ShadowProjectionInput&,const portable::ShadowProjectionQuery&)>;
void SetShadowProjectionDraw(portable::RenderDevice&,ShadowProjectionDraw);
// Column-major world-to-Vulkan-clip transform for the selected game camera.
std::array<float,16> CurrentViewProjection(portable::RenderDevice&);
// Draw an isolated group of meshes and particles with a clip-space offset.
// The viewport, depth buffer and scene camera remain unchanged.
void DrawWithViewProjection(portable::RenderDevice&,const std::array<float,16>&,
                            const std::function<void()>& draw);
// Synchronous use only. Installing a camera invalidates this reference.
const std::array<float,16>& CurrentViewProjectionRef(portable::RenderDevice&);
// Optional librw camera owner, installed by the backend before game use.
void SetCameraCallbacks(portable::RenderDevice&, std::function<void(const portable::RenderCamera&)>,
                        std::function<void()>, std::function<void()>);
void SetAmbientCallback(portable::RenderDevice&,std::function<void(const std::optional<std::array<float,4>>&)>);
void SetFrameCaptureHooks(portable::RenderDevice&,std::function<void()> record,std::function<void()> complete);
// Invoked after world/UI composition, while the main color attachment is still writable.
void SetMainFrameOverlay(portable::RenderDevice&,std::function<void()> draw);
void SplitFrameForSceneCapture(portable::RenderDevice&,std::function<void()> record,std::function<void()> complete);
}
