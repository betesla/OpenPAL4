#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace pal4::mods {
struct TextContent {
    std::string package, author, digest, lock, text;
    std::uint64_t generation{};
};
// Signed, owned bytes from the active configuration. No paths supplied by saves.
std::optional<TextContent> GetContent(std::string_view key);
}
