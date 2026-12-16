#pragma once
#include "core/scene/scene.h"
#include <span>
namespace pal4::portable {
// 标准 DDS 头、顶层 RGBA 和原始 BC mip 块。BC1/2 用 bcdec，BC3 匹配参考机采样；
// 渲染后端可原样上传支持的块，不引入SDK私有解码器。
Texture DecodeDdsTexture(std::span<const std::uint8_t> bytes);
// Decode a retained level using the same CPU path as the top level.
std::vector<std::uint8_t> DecodeTextureBlockLevel(const Texture&,std::size_t level);
}
