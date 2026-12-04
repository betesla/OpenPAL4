#pragma once

#include "core/effects/portable_shadow_camera.h"
#include <functional>

namespace rw { struct Camera; }

namespace pal4::graphics {
// The CPU camera owner shares native camera state and RenderWare algorithms.
// Graphics adapters supply their lifetime lease and auxiliary texture pass.
struct LibrwShadowCameraServices {
    portable::RenderDevice& device;
    std::shared_ptr<void> deviceLease;
    std::function<bool()> current;
    std::function<bool()> frameActive;
    std::function<bool(rw::Camera&, portable::RenderTexture&, portable::RenderTexture&,
                       bool repeated, std::uint32_t iterations, std::string&)> processTexture;
};
std::unique_ptr<portable::ShadowCamera> CreateLibrwShadowCameraWithServices(LibrwShadowCameraServices);
}
