#pragma once

#include "rw.h"
#include <cstdint>
#include <memory>

namespace pal4::vulkan {
// Call after rw::Engine::init and before rw::Engine::open. The caller remains
// responsible for the Vulkan render pass, submission and presentation.
rw::EngineOpenParams MakeLibrwVulkanOpenParams(rw::vulkan::AtomicSubmission submission);

// Owned by the Vulkan CPU raster. A cache can borrow the stamp without
// extending the raster lifetime. A completed write lock changes its revision.
struct RasterTextureStamp {
    std::uint64_t identity{};
    std::uint64_t revision{};
};
std::shared_ptr<const RasterTextureStamp> GetRasterTextureStamp(const rw::Raster&);
}
