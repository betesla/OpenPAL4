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
std::filesystem::path VulkanBackendVertexShader(portable::RenderBackend&);
rw::Camera* VulkanBackendCamera(portable::RenderBackend&);
bool VulkanBackendOwnsHost(portable::RenderBackend&,const Host&);
}
