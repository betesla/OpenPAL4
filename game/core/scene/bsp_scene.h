#pragma once
#include "core/scene/scene.h"
#include <functional>
#include <optional>
#include <span>
#include <string_view>
namespace pal4::portable {
// A missing image keeps its original material with no texture binding, as in
// RpMaterialStreamRead. Decoder errors for present images must propagate.
Scene ReadBspScene(std::span<const std::uint8_t> bsp,std::span<const std::uint8_t> light_config,
                   const std::function<std::optional<Texture>(std::string_view)>& texture,
                   const std::function<std::optional<Texture>(std::string_view)>& lightmap = {});
}
