#pragma once
#include "core/session/display_report.h"
namespace pal4::mods {
// Device targets are created once, before the first swapchain frame.
struct DisplayRequest {unsigned samples;bool required,crop;};
DisplayRequest BeginDisplayPolicy();
}
