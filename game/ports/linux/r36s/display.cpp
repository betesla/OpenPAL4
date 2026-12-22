#include "display.h"
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm.h>
#include <drm_mode.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace pal4::vulkan {
namespace {
constexpr unsigned width = 640, height = 480;
std::runtime_error Error(const char* what) { return std::runtime_error(std::string(what) + ": " + std::strerror(errno)); }
}
struct Display::Impl {
    int fd = -1;
    uint32_t handle = 0, fb = 0, pitch = 0, connector = 0;
    uint64_t size = 0;
    void* map = MAP_FAILED;
    drmModeCrtc* old = nullptr;
    bool active = false, headless = false;
    unsigned frames = 0;
    std::string capture;
    ~Impl() {
        if (active && old) drmModeSetCrtc(fd, old->crtc_id, old->buffer_id, old->x, old->y, &connector, 1, old->mode_valid ? &old->mode : nullptr);
        if (old) drmModeFreeCrtc(old);
        if (map != MAP_FAILED) munmap(map, size);
        if (fb) drmModeRmFB(fd, fb);
        if (handle) { drm_mode_destroy_dumb d{}; d.handle = handle; ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d); }
        if (fd >= 0) close(fd);
    }
    void init() {
        const char* h = std::getenv("PAL4_R36S_HEADLESS");
        headless = h && std::strcmp(h, "1") == 0;
        if (const char* p = std::getenv("PAL4_R36S_CAPTURE")) capture = p;
        if (headless) return;
        fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
        if (fd < 0) throw Error("open DRM card");
        drmModeRes* resources = drmModeGetResources(fd);
        if (!resources) throw Error("get DRM resources");
        drmModeConnector* conn = nullptr;
        drmModeModeInfo mode{};
        for (int i = 0; i < resources->count_connectors && !conn; ++i) {
            auto* candidate = drmModeGetConnector(fd, resources->connectors[i]);
            if (candidate && candidate->connection == DRM_MODE_CONNECTED) {
                for (int j = 0; j < candidate->count_modes; ++j) {
                    if (candidate->modes[j].hdisplay == width && candidate->modes[j].vdisplay == height) { mode = candidate->modes[j]; conn = candidate; break; }
                }
            }
            if (candidate && candidate != conn) drmModeFreeConnector(candidate);
        }
        if (!conn) { drmModeFreeResources(resources); throw std::runtime_error("no connected DRM connector with 640x480 mode"); }
        connector = conn->connector_id;
        drmModeEncoder* encoder = conn->encoder_id ? drmModeGetEncoder(fd, conn->encoder_id) : nullptr;
        uint32_t crtc = encoder ? encoder->crtc_id : 0;
        if (!crtc) {
            for (int i = 0; i < conn->count_encoders && !crtc; ++i) {
                auto* e = drmModeGetEncoder(fd, conn->encoders[i]);
                if (e) { for (int j = 0; j < resources->count_crtcs; ++j) if (e->possible_crtcs & (1u << j)) { crtc = resources->crtcs[j]; break; } drmModeFreeEncoder(e); }
            }
        }
        if (encoder) drmModeFreeEncoder(encoder);
        drmModeFreeConnector(conn);
        drmModeFreeResources(resources);
        if (!crtc || !(old = drmModeGetCrtc(fd, crtc))) throw std::runtime_error("cannot find DRM CRTC");
        drm_mode_create_dumb create{}; create.width = width; create.height = height; create.bpp = 32;
        if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0) throw Error("create DRM dumb buffer");
        handle = create.handle; pitch = create.pitch; size = create.size;
        if (drmModeAddFB(fd, width, height, 24, 32, pitch, handle, &fb)) throw Error("create DRM framebuffer");
        drm_mode_map_dumb m{}; m.handle = handle;
        if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m) < 0) throw Error("map DRM dumb buffer");
        map = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, m.offset);
        if (map == MAP_FAILED) throw Error("mmap DRM buffer");
        std::memset(map, 0, size);
        if (drmModeSetCrtc(fd, crtc, fb, 0, 0, &connector, 1, &mode)) throw Error("set DRM CRTC");
        active = true;
    }
    void present(const void* pixels, bool rgba) {
        if (!pixels) throw std::invalid_argument("null display pixels");
        const auto* src = static_cast<const uint8_t*>(pixels);
        if (!headless) for (unsigned y = 0; y < height; ++y) {
            auto* row = static_cast<uint8_t*>(map) + y * pitch;
            // DRM XRGB8888 ignores alpha. The preferred Vulkan BGRA format
            // already has the correct byte order on this little-endian CPU.
            if (!rgba) {
                std::memcpy(row, src + y * width * 4, width * 4);
                continue;
            }
            for (unsigned x = 0; x < width; ++x) {
                const auto* p = src + (y * width + x) * 4;
                row[4*x] = p[2]; row[4*x+1] = p[1]; row[4*x+2] = p[0]; row[4*x+3] = 0xff;
            }
        }
        if (!capture.empty() && frames++ % 60 == 0) {
            const std::string tmp = capture + ".tmp";
            FILE* f = std::fopen(tmp.c_str(), "wb");
            if (!f) throw Error("open capture");
            bool ok = std::fprintf(f, "P6\n%u %u\n255\n", width, height) > 0;
            for (unsigned i = 0; ok && i < width * height; ++i) {
                const auto* p = src + i * 4;
                const uint8_t rgb[] = {p[rgba ? 0 : 2], p[1], p[rgba ? 2 : 0]};
                ok = std::fwrite(rgb, 1, 3, f) == 3;
            }
            if (std::fclose(f) != 0) ok = false;
            if (!ok || std::rename(tmp.c_str(), capture.c_str()) != 0) { std::remove(tmp.c_str()); throw Error("write capture"); }
        }
    }
};
Display::Display() : impl_(std::make_unique<Impl>()) { impl_->init(); }
Display::~Display() = default;
void Display::Present(const void* pixels, bool rgba) { impl_->present(pixels, rgba); }
}
