#!/usr/bin/env bash
# Cross-build the SDL stack used by EntryAbility, libpal4input and libmain.
set -euo pipefail
: "${OHOS_SDK_NATIVE:?Set OHOS_SDK_NATIVE to the native SDK directory}"
: "${PAL4_CI_DEPS:?Set PAL4_CI_DEPS to the absolute dependency prefix}"
[[ "$PAL4_CI_DEPS" = /* ]] || { echo 'PAL4_CI_DEPS must be absolute' >&2; exit 1; }
export PATH="$OHOS_SDK_NATIVE/build-tools/cmake/bin:$OHOS_SDK_NATIVE/llvm/bin:$PATH"
cmake="$OHOS_SDK_NATIVE/build-tools/cmake/bin/cmake"
toolchain="$OHOS_SDK_NATIVE/build/cmake/ohos.toolchain.cmake"
[[ -x "$cmake" && -f "$toolchain" ]] || { echo "Missing OHOS CMake or toolchain: $OHOS_SDK_NATIVE" >&2; exit 1; }
work=$(mktemp -d "${TMPDIR:-/tmp}/pal4-ohos-sdl.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
sdl3="$PAL4_CI_DEPS/SDL3-shared"
sdl2="$PAL4_CI_DEPS/sdl2compat"
runtime="$PAL4_CI_DEPS/runtime"
mkdir -p "$PAL4_CI_DEPS/downloads" "$runtime"

fetch() {
    local repo=$1 rev=$2 sha=$3 archive="$PAL4_CI_DEPS/downloads/$1-$2.tar.gz"
    if ! printf '%s  %s\n' "$sha" "$archive" | sha256sum --check --status -; then
        curl -fsSL --retry 3 -o "$archive.part" "https://codeload.github.com/libsdl-org/$repo/tar.gz/$rev"
        printf '%s  %s\n' "$sha" "$archive.part" | sha256sum --check -
        mv -f "$archive.part" "$archive"
    fi
    mkdir -p "$work/$repo"
    tar -xzf "$archive" --strip-components=1 -C "$work/$repo"
}

# The SDK may suppress SONAME versioning in its platform file. ArkTS imports
# libSDL3.so directly; the two SDL2 libraries must retain their Unix ABI names.
echo 'set(CMAKE_PLATFORM_NO_VERSIONED_SONAME ON)' > "$work/plain.cmake"
echo 'set(CMAKE_PLATFORM_NO_VERSIONED_SONAME OFF)' > "$work/versioned.cmake"
build() {
    local repo=$1 prefix=$2 naming=$3
    shift 3
    "$cmake" -G Ninja -S "$work/$repo" -B "$work/$repo-build" \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DOHOS_ARCH=arm64-v8a \
        -DOHOS_COMPATIBLE_SDK_VERSION=16.0.0 -DOHOS_STL=c++_shared \
        -DCMAKE_PROJECT_INCLUDE="$work/$naming.cmake" \
        -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_SKIP_RPATH=ON \
        -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-z,max-page-size=16384" "$@"
    "$cmake" --build "$work/$repo-build" -j4
    "$cmake" --install "$work/$repo-build" --strip
}

# SDL's official OpenHarmony backend, including the five-argument ArkTS bridge,
# OHNativeWindow properties, OHAudio and the SDL_main loader for libmain.so.
fetch SDL 27a66410865b9e1fbe801a6c30c0684689254357 \
    1cb5303de6d1b01ac37496ed2070fc106264e9fef5f67dc185d08029b714e434
build SDL "$sdl3" plain -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_INSTALL=ON \
    -DSDL_INSTALL_CPACK=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
    -DSDL_AUDIO=ON -DSDL_VIDEO=ON -DSDL_VULKAN=ON

# release-2.32.76: __OHOS__ selects dlopen("libSDL3.so") and exports SDL_main.
fetch sdl2-compat 64c6be886c50a7ff5ba309464902ba1f8b6ac8e8 \
    298e18bb50e2361fb8b9d55e4d37dc3a2701db4dc4c17cd0521694a822f0f94c
build sdl2-compat "$sdl2" versioned -DSDL3_INCLUDE_DIRS="$sdl3/include" \
    -DSDL3_DIR="$sdl3/lib/cmake/SDL3" -DSDL2COMPAT_X11=OFF -DSDL2COMPAT_TESTS=OFF \
    -DSDL2COMPAT_INSTALL=ON -DSDL2COMPAT_INSTALL_CPACK=OFF -DSDL2COMPAT_STATIC=OFF
test -s "$sdl2/lib/cmake/SDL2/SDL2Config.cmake"

# release-2.8.2: WAV, built-in minimp3 and stb_vorbis require no extra DSOs.
fetch SDL_mixer b208916aed9250fe434360e6c6a95f0697bb7b01 \
    f503e37eb7b7a4fab99448d849be1aa4154536fd41a5291f3db7afbb3777c252
build SDL_mixer "$sdl2" versioned -DSDL2_DIR="$sdl2/lib/cmake/SDL2" \
    -DBUILD_SHARED_LIBS=ON -DSDL2MIXER_INSTALL=ON -DSDL2MIXER_SAMPLES=OFF \
    -DSDL2MIXER_WAVE=ON -DSDL2MIXER_MP3=ON -DSDL2MIXER_MP3_MINIMP3=ON \
    -DSDL2MIXER_VORBIS=STB -DSDL2MIXER_CMD=OFF -DSDL2MIXER_MOD=OFF \
    -DSDL2MIXER_MIDI=OFF -DSDL2MIXER_OPUS=OFF -DSDL2MIXER_WAVPACK=OFF
test -s "$sdl2/include/SDL2/SDL_mixer.h"

stage() {
    local file=$1 name=${1##*/}
    readelf -h "$file" | grep -E 'Machine:.*AArch64'
    readelf -d "$file" | grep -F '(SONAME)' | grep -F "[$name]"
    install -m 755 "$file" "$runtime/$name"
}
stage "$sdl3/lib/libSDL3.so"
stage "$sdl2/lib/libSDL2-2.0.so.0"
stage "$sdl2/lib/libSDL2_mixer-2.0.so.0"
readelf -d "$runtime/libSDL2_mixer-2.0.so.0" | grep -F '(NEEDED)' | grep -F '[libSDL2-2.0.so.0]'
grep -aFq 'provideArkTSObjects' "$runtime/libSDL3.so"
grep -aFq 'SDL.window.openharmony.window' "$runtime/libSDL3.so"
grep -aFq 'libSDL3.so' "$runtime/libSDL2-2.0.so.0"
