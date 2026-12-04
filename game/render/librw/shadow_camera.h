#pragma once
#include "core/effects/portable_shadow_camera.h"
#include "render/librw/librw_device.h"
namespace pal4::graphics {
std::unique_ptr<portable::ShadowCamera> CreateLibrwShadowCamera(std::shared_ptr<LibrwDevice>);
std::array<rw::Frame*,2> LibrwShadowCameraFrames(const portable::ShadowCamera&,const std::shared_ptr<LibrwDevice>&);
}
