#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>
namespace pal4::portable {
// Owns one seekable UI package stream. No renderer, widget engine or cwd state.
class UiResources final {
public:
    explicit UiResources(const std::filesystem::path& game_root);
    ~UiResources();
    UiResources(const UiResources&)=delete;
    UiResources& operator=(const UiResources&)=delete;
    std::optional<std::vector<std::uint8_t>> Read(std::string_view member) const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
std::optional<std::vector<std::uint8_t>> ReadUiSaveThumbnail(const std::filesystem::path& root,std::string_view member);
}
