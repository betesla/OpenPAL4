#!/usr/bin/env bash
# Run in the pinned devkitPro devkitA64 image (switch-dev + switch-portlibs).
set -euo pipefail
if [[ $# != 1 ]]; then echo "usage: bash tools/ci/switch.sh OUTPUT_DIR" >&2; exit 2; fi
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
work=$(mktemp -d "${RUNNER_TEMP:-/tmp}/openpal4-switch.XXXXXXXX")
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export PATH="$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$PATH"
toolchain="$DEVKITPRO/cmake/Switch.cmake"
[[ -f "$toolchain" ]] || { echo "Missing devkitPro Switch toolchain: $toolchain" >&2; exit 1; }
"$DEVKITPRO/portlibs/switch/bin/aarch64-none-elf-pkg-config" --modversion sdl2 SDL2_mixer mpv libcurl
if ! command -v glslangValidator >/dev/null; then
  # Use the image's base Debian repositories, not the optional backports mirror.
  apt_options=(-o Dir::Etc::sourcelist=/etc/apt/sources.list.d/debian.sources -o Dir::Etc::sourceparts=-)
  apt-get "${apt_options[@]}" update
  apt-get "${apt_options[@]}" install -y --no-install-recommends glslang-tools
fi

fetch() {
  curl --fail --location --retry 3 "$1" -o "$work/$2"
  printf '%s  %s\n' "$3" "$work/$2" | sha256sum --check -
}
fetch https://github.com/jhuz0/nvk-switch/releases/download/nvk-switch-mesa-25.0.7-r1/nvk-switch-25.0.7.tar.xz \
  nvk.tar.xz 4ab244f982dc078aaff8c58640d7cf8a0f3ab43bbf2daadfd00c02fbf352af86
tar -xJf "$work/nvk.tar.xz" -C "$work" lib/libvulkan.a NOTICE.md
# The NVK bundle omits vk_video; use the complete header set tested on Switch.
fetch https://codeload.github.com/KhronosGroup/Vulkan-Headers/tar.gz/refs/tags/v1.3.275 \
  headers.tar.gz 7161da645dbd33fd4ea61eec08e0d77389a640010acbf4afc00234f84df9b314
tar -xzf "$work/headers.tar.gz" -C "$work" --strip-components=1 Vulkan-Headers-1.3.275/include

cmake -S "$repo/game/ports/switch" -B "$work/build" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DNVK_ARCHIVE="$work/lib/libvulkan.a" -DVULKAN_HEADERS="$work/include"
cmake --build "$work/build" --target pal4_switch_vulkan_nro -j2
nro="$work/build/vulkan"
python3 "$repo/game/ports/switch/package_launcher.py" "$nro/pal4_vulkan.nro" "$1" \
  --notes "$(cat "$repo/game/ports/switch/release-notes.txt")"
test ! -e "$1/pal4_dev_launcher.nro"
if compgen -G "$1/*-SD.zip" >/dev/null; then echo "Unexpected legacy HOME package" >&2; exit 1; fi
cp "$work/NOTICE.md" "$1/NVK-NOTICE.md"
(cd "$1" && sha256sum --check SHA256SUMS.txt)
