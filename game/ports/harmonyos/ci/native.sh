#!/usr/bin/env bash
set -euo pipefail
: "${OHOS_SDK_NATIVE:?}" "${PAL4_CI_DEPS:?}" "${RUNNER_TEMP:?}"
sources="$PAL4_CI_DEPS/sources"
mkdir -p "$sources/openal-soft-src" "$sources/freetype-src"
fetch() {
    curl -fsSL --retry 3 "$1" -o "$sources/$2"
    printf '%s  %s\n' "$3" "$sources/$2" | sha256sum -c -
}
fetch https://codeload.github.com/kcat/openal-soft/tar.gz/dc7d7054a5b4f3bec1dc23a42fd616a0847af948 openal-soft-pinned.tar.gz dd733d74c33b106b90f83a0e0e9917b39aa401162ff8da23d7948615dcb92ef7
tar xzf "$sources/openal-soft-pinned.tar.gz" -C "$sources/openal-soft-src"
fetch https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.zip freetype.zip a7165cb405dfce349ae64d6f59efb2567565ca8edbacbeff2a8d0e4cfa779cf5
unzip -qo "$sources/freetype.zip" -d "$sources/freetype-src"

build="$RUNNER_TEMP/pal4-native"
libs="$RUNNER_TEMP/hap-libs"
mkdir -p "$libs"
cp -L "$PAL4_CI_DEPS"/runtime/* "$libs/"
cp -L "$OHOS_SDK_NATIVE/llvm/lib/aarch64-linux-ohos/libc++_shared.so" "$libs/"
cmake="$OHOS_SDK_NATIVE/build-tools/cmake/bin/cmake"
"$cmake" -G Ninja -S game/ports/harmonyos/ohos-app/entry/src/main/cpp -B "$build" \
    -DCMAKE_TOOLCHAIN_FILE="$OHOS_SDK_NATIVE/build/cmake/ohos.toolchain.cmake" \
    -DOHOS_ARCH=arm64-v8a -DOHOS_STL=c++_shared -DOHOS_COMPATIBLE_SDK_VERSION=16.0.0 \
    -DCMAKE_PLATFORM_NO_VERSIONED_SONAME=1 -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache \
    -DCMAKE_LIBRARY_OUTPUT_DIRECTORY="$libs" -DCMAKE_SKIP_RPATH=ON
"$cmake" --build "$build" --target main pal4input steam_codec -j4
ccache -s
ls -lh "$libs"
# SDL3 resolves this symbol with dlsym; a string in a stripped binary is not enough.
readelf --dyn-syms --wide "$libs/libmain.so" |
    awk '$4 == "FUNC" && $5 == "GLOBAL" && $6 == "DEFAULT" && $7 != "UND" && $8 == "SDL_main" { found=1 } END { exit !found }' ||
    { echo "libmain.so does not export SDL_main" >&2; exit 1; }
for lib in "$libs"/*.so*; do
    readelf -h "$lib" | grep -E 'Machine:.*AArch64'
    readelf -d "$lib" | grep NEEDED
done
