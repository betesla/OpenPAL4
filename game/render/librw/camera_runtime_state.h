#pragma once
#include "core/effects/render_frame_runtime_state.h"
namespace rw {struct Camera;}
namespace pal4::graphics::camera_state {
void ValidateFog(const portable::RenderFogRuntimeState&);
portable::RenderCameraNumericState CaptureNumeric(const rw::Camera&);
void ValidateNumeric(const portable::RenderCameraNumericState&);
void ValidateComposition(const portable::RenderCameraRuntimeState&);
void ApplyNumeric(rw::Camera&,const portable::RenderCameraNumericState&)noexcept;
}
