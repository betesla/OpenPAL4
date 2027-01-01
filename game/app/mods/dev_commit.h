#pragma once

#include <nlohmann/json.hpp>
#include <string_view>

namespace pal4::mods {
// All three commits replace the entire generation, including services not
// touched by the edit. The Android variants leave the on-disk lock alone.
// No plan, status, rejected commit or user-defined service can publish a mount.
inline bool PublishesGeneration(const nlohmann::json& request, std::string_view response) {
    const auto op = request.find("op");
    if (op == request.end() || !op->is_string()) return false;
    const auto& name = op->get_ref<const std::string&>();
    if (name != "apply" && name != "code.apply" && name != "post.apply") return false;
    const auto result = nlohmann::json::parse(response, nullptr, false);
    if (!result.is_object() || result.contains("error")) return false;
    if (name == "apply") return result.contains("active") && result.at("active") == true;
    return result.contains("applied") && result.at("applied") == true;
}
} // namespace pal4::mods
