# Switch Vulkan raster probe

Build with the devkitPro Switch toolchain, glslangValidator, Vulkan headers
(`VULKAN_HEADERS`), and the Horizon NVK archive (`NVK_ARCHIVE`). The probe
compiles the Windows Vulkan `atomic_basic.vert` and `atomic_basic.frag` directly
from their source directory.

Install the NRO under `sdmc:/switch/pal4-vulkan-probe/`. In PAL4 Dev Launcher
1.2, press X or send `DIAG VULKAN_PROBE` to its UDP control port. The probe
samples the texture in both material slots, draws overlapping geometry with
depth testing, and verifies the result by reading the center pixel from GPU
memory. When launched through Dev Launcher it also presents the raster output
through a native Switch VI swapchain, writes `latest.log` beside the NRO, and
returns to the launcher. Starting from hbmenu runs the offscreen test and waits
for Plus.

This is a functional smoke test. It does not measure game performance or
replace same-scene benchmarking against the Switch GL3 backend.
