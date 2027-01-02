#pragma once
#include <cstdint>
#include <string_view>

namespace pal4::switch_game {
// The GM20B port of NVK reports the desktop 1 ns period but returns raw
// Maxwell counter ticks. libnx's dkTimestampToNs uses 625/384 ns per tick.
// Keep the advertised period if a driver starts reporting it correctly.
constexpr double GpuTickNanoseconds(std::uint32_t vendor,std::string_view device,double period) noexcept {
    return vendor==0x10de && device=="NVIDIA Tegra X1 (NVK gm20b)" && period==1.
        ?625./384.:period;
}
}
