#pragma once
#include "core/effects/render_backend.h"
#include "vulkan_host.h"
#include "atomic_raster.h"
#include <filesystem>

namespace rw {struct Camera;}
namespace pal4::vulkan {
// Experimental integration boundary. Scene resources must be destroyed before
// this backend; Host and SDL window must outlive it. Unsupported game resource
// factories throw until their Vulkan implementations exist.
std::unique_ptr<portable::RenderBackend> CreateVulkanBackend(
    Host&, const std::filesystem::path& vertexShader, const std::filesystem::path& fragmentShader);
// Shader lease borrows Host and must retire before its Vulkan backend.
std::shared_ptr<void> AcquireVulkanMatFxShaders(portable::RenderBackend&);
void SetVulkanReducedDetail(portable::RenderBackend&,bool);
void SetVulkanAtomicProfiling(portable::RenderBackend&,bool);
AtomicRasterMetrics VulkanAtomicMetrics(portable::RenderBackend&);
// [PAL4_OHOS 启用] 标题界面逐帧预热场景管线；返回 true 表示仍有未编译变体。
bool VulkanBackendWarmupStep(portable::RenderBackend&, unsigned budget = 2);
// [PAL4_OHOS 启用] 首次导入资源后的全量管线预热，返回剩余变体数。
unsigned VulkanBackendFullWarmupStep(portable::RenderBackend&, unsigned budget = 8);
std::filesystem::path VulkanBackendVertexShader(portable::RenderBackend&);
rw::Camera* VulkanBackendCamera(portable::RenderBackend&);
bool VulkanBackendOwnsHost(portable::RenderBackend&,const Host&);
}
