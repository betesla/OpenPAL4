#include "librw_vulkan_device.h"

#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace pal4::vulkan {
namespace {
struct DeviceState {
    std::array<void*, rw::GSALPHATESTREF + 1> renderStates{};
    rw::Camera* activeCamera{};
} state;
std::unordered_map<const rw::Raster*, std::shared_ptr<RasterTextureStamp>> rasterStamps;
std::uint64_t lastRasterIdentity{};

[[noreturn]] void Unsupported() {
    throw std::logic_error("operation is unavailable on the Vulkan librw adapter");
}

int DeviceSystem(rw::DeviceReq request, void*, rw::int32) {
    switch (request) {
    case rw::DEVICEOPEN:
        state = {};
        return 1;
    case rw::DEVICEINIT:
    case rw::DEVICEFINALIZE:
    case rw::DEVICETERM:
        return 1;
    case rw::DEVICECLOSE:
        state = {};
        return 1;
    default:
        return 0;
    }
}

void BeginCamera(rw::Camera* camera) {
    if (!camera || state.activeCamera) throw std::logic_error("Vulkan librw camera update is already active or invalid");
    state.activeCamera = camera;
}

void EndCamera(rw::Camera* camera) {
    if (!camera || state.activeCamera != camera) throw std::logic_error("Vulkan librw camera update does not match the active camera");
    state.activeCamera = nullptr;
}

void SetState(rw::int32 id, void* value) {
    state.renderStates.at(id) = value;
    if (id == rw::TEXTUREADDRESS) {
        state.renderStates[rw::TEXTUREADDRESSU] = value;
        state.renderStates[rw::TEXTUREADDRESSV] = value;
    }
}

void* GetState(rw::int32 id) {
    return state.renderStates.at(id);
}

void* DestroyRaster(void* object, rw::int32, rw::int32) {
    auto* raster = static_cast<rw::Raster*>(object);
    if (raster->platform == rw::PLATFORM_VULKAN && raster->parent == raster &&
        !(raster->flags & rw::Raster::DONTALLOCATE)) {
        rasterStamps.erase(raster);
        rwFree(raster->pixels);
    }
    return object;
}

rw::Raster* CreateRaster(rw::Raster* raster) {
    if (raster->flags & rw::Raster::DONTALLOCATE) return raster;
    if ((raster->type != rw::Raster::NORMAL && raster->type != rw::Raster::TEXTURE) ||
        (raster->format != rw::Raster::DEFAULT && raster->format != rw::Raster::C8888) ||
        (raster->depth != 0 && raster->depth != 32) ||
        raster->width <= 0 || raster->width > std::numeric_limits<int>::max() / 4 ||
        raster->height <= 0 ||
        static_cast<std::size_t>(raster->height) >
            std::numeric_limits<std::size_t>::max() / (4 * raster->width)) {
        raster->destroy();
        return nullptr;
    }
    raster->depth = 32;
    raster->format = rw::Raster::C8888;
    raster->stride = raster->width * 4;
    const auto size = static_cast<std::size_t>(raster->stride) * raster->height;
    raster->pixels = static_cast<rw::uint8*>(rwMalloc(size, rw::MEMDUR_EVENT));
    if (!raster->pixels) {
        raster->destroy();
        return nullptr;
    }
    std::memset(raster->pixels, 0, size);
    try {
        if (lastRasterIdentity == std::numeric_limits<std::uint64_t>::max())
            throw std::overflow_error("Vulkan raster identity exhausted");
        auto stamp = std::make_shared<RasterTextureStamp>();
        stamp->identity = ++lastRasterIdentity;
        if (!rasterStamps.emplace(raster, std::move(stamp)).second)
            throw std::logic_error("duplicate Vulkan raster identity");
    } catch (...) {
        raster->destroy();
        throw;
    }
    return raster;
}

rw::uint8* LockRaster(rw::Raster* raster, rw::int32 level, rw::int32 mode) {
    constexpr auto lockBits = rw::Raster::PRIVATELOCK_READ | rw::Raster::PRIVATELOCK_WRITE;
    if (level || !(mode & (rw::Raster::LOCKREAD | rw::Raster::LOCKWRITE)) ||
        (raster->privateFlags & lockBits) || !raster->pixels)
        return nullptr;
    if (mode & rw::Raster::LOCKREAD) raster->privateFlags |= rw::Raster::PRIVATELOCK_READ;
    if (mode & rw::Raster::LOCKWRITE) raster->privateFlags |= rw::Raster::PRIVATELOCK_WRITE;
    return raster->pixels;
}

void UnlockRaster(rw::Raster* raster, rw::int32 level) {
    if (level) Unsupported();
    if (raster->privateFlags & rw::Raster::PRIVATELOCK_WRITE) {
        if (const auto stamp = rasterStamps.find(raster); stamp != rasterStamps.end())
            ++stamp->second->revision;
    }
    raster->privateFlags &= ~(rw::Raster::PRIVATELOCK_READ | rw::Raster::PRIVATELOCK_WRITE);
}

rw::bool32 FindFormat(rw::Image* image, rw::int32 type, rw::int32* width, rw::int32* height,
                      rw::int32* depth, rw::int32* format) {
    if ((type != rw::Raster::NORMAL && type != rw::Raster::TEXTURE) ||
        (image->depth != 24 && image->depth != 32))
        return 0;
    *width = image->width;
    *height = image->height;
    *depth = 32;
    *format = rw::Raster::C8888 | type;
    return 1;
}

rw::bool32 FromImage(rw::Raster* raster, rw::Image* image) {
    if (!image->pixels || image->width != raster->width || image->height != raster->height ||
        (image->depth != 24 && image->depth != 32)) return 0;
    auto* dst = LockRaster(raster, 0, rw::Raster::LOCKWRITE);
    if (!dst) return 0;
    for (int row = 0; row < raster->height; ++row) {
        auto* out = dst + static_cast<std::size_t>(row) * raster->stride;
        auto* src = image->pixels + static_cast<std::size_t>(row) * image->stride;
        if (image->depth == 32) std::memcpy(out, src, raster->stride);
        else for (int column = 0; column < raster->width; ++column)
            rw::conv_RGBA8888_from_RGB888(out + 4 * column, src + 3 * column);
    }
    UnlockRaster(raster, 0);
    return 1;
}

rw::Image* ToImage(rw::Raster* raster) {
    auto* src = LockRaster(raster, 0, rw::Raster::LOCKREAD);
    if (!src) return nullptr;
    auto* image = rw::Image::create(raster->width, raster->height, 32);
    if (image) {
        image->allocate();
        if (image->pixels) {
            for (int row = 0; row < raster->height; ++row)
                std::memcpy(image->pixels + static_cast<std::size_t>(row) * image->stride,
                            src + static_cast<std::size_t>(row) * raster->stride, raster->stride);
        } else {
            image->destroy();
            image = nullptr;
        }
    }
    UnlockRaster(raster, 0);
    return image;
}
}

std::shared_ptr<const RasterTextureStamp> GetRasterTextureStamp(const rw::Raster& raster) {
    const auto found = rasterStamps.find(&raster);
    return found == rasterStamps.end() ? nullptr : found->second;
}

rw::EngineOpenParams MakeLibrwVulkanOpenParams(rw::vulkan::AtomicSubmission submission) {
    if (rw::Engine::state != rw::Engine::Initialized) throw std::logic_error("initialize librw before configuring its Vulkan adapter");
    const auto plugin = MAKEPLUGINID(rw::VEND_RASTER, rw::PLATFORM_VULKAN);
    if (rw::Raster::s_plglist.getPluginOffset(plugin) < 0)
        rw::Raster::registerPlugin(0, plugin, nullptr, DestroyRaster, nullptr);
    rw::EngineOpenParams params{};
    params.submission = submission;
    params.device = {
        0.0f, 1.0f, BeginCamera, EndCamera,
        [](rw::Camera*, rw::RGBA*, rw::uint32) { Unsupported(); },
        [](rw::Raster*, rw::uint32) { Unsupported(); },
        [](rw::Raster*, rw::int32, rw::int32) -> rw::bool32 { Unsupported(); },
        SetState, GetState,
        [](void*, rw::int32, rw::int32, rw::int32) { Unsupported(); },
        [](void*, rw::int32, rw::int32, rw::int32, rw::int32) { Unsupported(); },
        [](rw::PrimitiveType, void*, rw::int32) { Unsupported(); },
        [](rw::PrimitiveType, void*, rw::int32, void*, rw::int32) { Unsupported(); },
        [](void*, rw::int32, rw::Matrix*, rw::uint32) { Unsupported(); },
        [](rw::PrimitiveType) { Unsupported(); },
        [](rw::PrimitiveType, void*, rw::int32) { Unsupported(); },
        [] { Unsupported(); }, DeviceSystem
    };
    params.driver = {
        nullptr, 0, CreateRaster, LockRaster, UnlockRaster,
        [](rw::Raster*, rw::int32) -> rw::uint8* { return nullptr; },
        [](rw::Raster*) { Unsupported(); },
        [](rw::Raster* raster) -> rw::int32 { return raster->pixels ? 1 : 0; },
        FindFormat, FromImage, ToImage
    };
    return params;
}
}
