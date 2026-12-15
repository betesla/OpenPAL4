#pragma once
#include <filesystem>
#include <string_view>

namespace pal4::switch_game {
inline constexpr std::string_view shader_override_root="sdmc:/switch/pal4-vulkan/shaders/";

inline std::filesystem::path VulkanShaderPath(std::string_view filename){
    const auto override_file=std::filesystem::path(shader_override_root)/filename;
    std::error_code error;
    if(std::filesystem::is_regular_file(override_file,error))return override_file;
    return std::filesystem::path("romfs:/shaders")/filename;
}
}
