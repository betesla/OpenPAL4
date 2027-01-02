#pragma once

#include "rw.h"
#include <cstdint>
#include <memory>

namespace pal4::portable { struct Texture; }

namespace pal4::vulkan {
// Call after rw::Engine::init and before rw::Engine::open. The caller remains
// responsible for the Vulkan render pass, submission and presentation.
rw::EngineOpenParams MakeLibrwVulkanOpenParams(rw::vulkan::AtomicSubmission submission);

// The raster owns a snapshot of the source pixels. Writes must go through
// LOCKWRITE so the adapter can detach it and invalidate the sampled image.
rw::Raster* CreateTextureRaster(const portable::Texture& source);

// Owned by the Vulkan CPU raster. A cache can borrow the stamp without
// extending the raster lifetime. A completed write lock changes its revision.
struct RasterTextureStamp {
    std::uint64_t identity{};
    std::uint64_t revision{};
};
std::shared_ptr<const RasterTextureStamp> GetRasterTextureStamp(const rw::Raster&);
// A value snapshot for immediate comparisons. Zero identity = no registered
// raster. Only new cache entries need a lease to track later writes/destruction.
RasterTextureStamp ReadRasterTextureStamp(const rw::Raster&);
}
