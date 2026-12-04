#pragma once
#include "core/base/fog_config.h"
#include <optional>
namespace pal4::portable {
class RenderDevice;
// Shared original game policy, applied to the current real device state.
// Missing/inactive configuration performs no device access.
void ApplyChapterFog(const std::optional<FogConfigState>&,RenderDevice&);
void ClearChapterFog(const std::optional<FogConfigState>&,RenderDevice&);
}
