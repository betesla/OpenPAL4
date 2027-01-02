#!/usr/bin/env bash
# Build the Bink-only FFmpeg libraries for the HarmonyOS arm64 CI target.
set -euo pipefail
: "${OHOS_SDK_NATIVE:?Set OHOS_SDK_NATIVE to the OHOS native SDK directory}"
: "${PAL4_CI_DEPS:?Set PAL4_CI_DEPS to an absolute dependency cache directory}"
case "$PAL4_CI_DEPS" in /*) ;; *) echo 'PAL4_CI_DEPS must be absolute' >&2; exit 1 ;; esac

version=7.1.1
# https://tracker.debian.org/news/1625619/accepted-ffmpeg-7711-1-source-into-unstable/
sha256=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
archive="${PAL4_CI_DEPS}/downloads/ffmpeg-${version}.tar.xz"
prefix="${PAL4_CI_DEPS}/FFmpeg"
bin="${OHOS_SDK_NATIVE}/llvm/bin"
sysroot="${OHOS_SDK_NATIVE}/sysroot"
toolchain="${OHOS_SDK_NATIVE}/build/cmake/ohos.toolchain.cmake"
for path in "$toolchain" "$bin/clang" "$bin/llvm-ar" "$bin/llvm-ranlib" "$bin/llvm-nm" "$bin/llvm-strip" "$sysroot"; do
    [[ -e "$path" ]] || { echo "Missing OHOS SDK component: $path" >&2; exit 1; }
done
mkdir -p "$(dirname "$archive")" "$prefix"
if [[ -f "$archive" ]] && ! printf '%s  %s\n' "$sha256" "$archive" | sha256sum -c - >/dev/null; then
    rm -f "$archive"
fi
if [[ ! -f "$archive" ]]; then
    tmp_download="${archive}.part"
    curl --fail --location --retry 3 --output "$tmp_download" "https://ffmpeg.org/releases/ffmpeg-${version}.tar.xz"
    printf '%s  %s\n' "$sha256" "$tmp_download" | sha256sum -c -
    mv -f "$tmp_download" "$archive"
fi
printf '%s  %s\n' "$sha256" "$archive" | sha256sum -c -
work=$(mktemp -d "${TMPDIR:-/tmp}/pal4-ohos-ffmpeg.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
tar -xJf "$archive" -C "$work"
mkdir -p "$work/build"
cd "$work/build"
"$work/ffmpeg-${version}/configure" \
    --prefix="$prefix" --target-os=linux --arch=aarch64 --enable-cross-compile \
    --cc="$bin/clang" --ar="$bin/llvm-ar" --ranlib="$bin/llvm-ranlib" \
    --nm="$bin/llvm-nm" --strip="$bin/llvm-strip" \
    --sysroot="$sysroot" --extra-cflags='--target=aarch64-linux-ohos' \
    --extra-ldflags='--target=aarch64-linux-ohos' \
    --disable-autodetect --disable-vulkan --disable-programs --disable-doc --disable-network --disable-everything --disable-asm \
    --enable-static --disable-shared --enable-pic --enable-avcodec --enable-avformat \
    --enable-avutil --enable-swscale --enable-swresample --enable-demuxer=bink \
    --enable-decoder=bink,binkaudio_dct,binkaudio_rdft --enable-protocol=file
make -j4
make install
