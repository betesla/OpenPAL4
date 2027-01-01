#pragma once
#include <stdexcept>
namespace pal4::sdl_game {
// No command buffer supplied pixels for this iteration (e.g. scene handoff).
// Allocation, device and file errors are NOT transient empty frames.
struct NoFrame final : std::logic_error {
    NoFrame() : std::logic_error("no captured Vulkan player frame") {}
};
}
