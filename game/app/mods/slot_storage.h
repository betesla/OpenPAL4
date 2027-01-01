#pragma once

#include <nlohmann/json.hpp>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <stdexcept>

namespace pal4::mods {
// The SDL owner and the signed host are different shared libraries. Pass one
// session-scoped, root-bound record, never commands or paths from a package.
struct SlotStorage {
    std::filesystem::path root,store,user;
    static constexpr const char* variable="PAL4_PRIVATE_SLOT_STORAGE";
    std::string encode() const {
        return nlohmann::json{{"root",root.string()},{"store",store.string()},{"user",user.string()}}.dump();
    }
    static std::optional<SlotStorage> current(const std::filesystem::path& selected) {
        const auto* value=std::getenv(variable);
        if(!value)return {};
        const auto config=nlohmann::json::parse(value);
        SlotStorage paths{config.at("root").get<std::string>(),config.at("store").get<std::string>(),
                          config.at("user").get<std::string>()};
        if(paths.root!=selected || !paths.store.is_absolute() || !paths.user.is_absolute())
            throw std::runtime_error("Private engine slot cannot access another profile");
        return paths;
    }
};
} // namespace pal4::mods
