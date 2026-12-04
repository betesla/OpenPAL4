#pragma once
#include "core/scene/scene.h"
#include <span>
namespace pal4::portable {
// 标准DDS头、顶层RGBA和原始BC mip块。RGBA由第三方bcdec解码；
// 渲染后端可原样上传支持的块，不引入SDK私有解码器。
Texture DecodeDdsTexture(std::span<const std::uint8_t> bytes);
// Decode a retained level through bcdec; independent of any GPU/context.
std::vector<std::uint8_t> DecodeTextureBlockLevel(const Texture&,std::size_t level);
}
