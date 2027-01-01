#!/bin/sh
set -eu
# 参数：FFmpeg 源码、Linux NDK、输出根目录、ABI；不包含任何游戏数据。
source_dir=$1
ndk_dir=$2
output_dir=$3
abi=$4
case "$abi" in
    x86_64) arch=x86_64; target=x86_64-linux-android; asm_option=--disable-asm ;;
    arm64-v8a) arch=aarch64; target=aarch64-linux-android; asm_option=--disable-x86asm ;;
    *) echo "不支持的 ABI: $abi" >&2; exit 1 ;;
esac
bin="$ndk_dir/toolchains/llvm/prebuilt/linux-x86_64/bin"
mkdir -p "$output_dir/build-$abi" "$output_dir/$abi"
cd "$output_dir/build-$abi"
"$source_dir/configure" --prefix="$output_dir/$abi" --target-os=android --arch="$arch" \
    --enable-cross-compile --cc="$bin/${target}26-clang" --ar="$bin/llvm-ar" \
    --ranlib="$bin/llvm-ranlib" --nm="$bin/llvm-nm" --strip="$bin/llvm-strip" \
    --disable-programs --disable-doc --disable-network --disable-everything "$asm_option" \
    --enable-static --disable-shared --enable-pic --enable-avcodec --enable-avformat \
    --enable-avutil --enable-swscale --enable-swresample --enable-demuxer=bink,mov \
    --enable-decoder=bink,binkaudio_dct,binkaudio_rdft,hevc,aac --enable-parser=hevc,aac --enable-protocol=file
make -j2
make install
