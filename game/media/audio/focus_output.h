#pragma once
#include <atomic>

namespace pal4::audio {
// Read from both the SDL post-effect and the OpenAL post-mix callback.
// Never represents user gain, and is deliberately absent from settings.
inline std::atomic_bool mutedByFocus{};
}
