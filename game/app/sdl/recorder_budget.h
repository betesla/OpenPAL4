#pragma once
#include <cstdint>
#include <limits>
namespace pal4::sdl_game::recording {
// Space is reserved for MP4 finalization and an index proportional to the
// number of already-written frames. No duration, file-size or clip-count cap.
inline std::uintmax_t FinalizationReserve(std::uint64_t frames) noexcept {
 constexpr std::uintmax_t base=128ull*1024ull*1024ull,perFrame=64;
 constexpr auto max=std::numeric_limits<std::uintmax_t>::max();
 if(frames>(max-base)/perFrame)return max;
 return base+static_cast<std::uintmax_t>(frames)*perFrame;
}
inline bool HasRecordingReserve(std::uintmax_t available,std::uint64_t frames) noexcept {
 return available!=std::numeric_limits<std::uintmax_t>::max() && available>=FinalizationReserve(frames);
}
}
