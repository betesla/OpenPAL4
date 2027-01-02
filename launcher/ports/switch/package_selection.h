#pragma once
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace pal4::switch_game {
// The opt-in belongs to the displayed package, never to the whole directory.
class PackageSelection {
    std::vector<std::filesystem::path> files;
    std::size_t selected{};
    bool option{};

  public:
    void Reset(std::vector<std::filesystem::path> paths) {
        files = std::move(paths);
        selected = 0;
        option = false;
    }
    bool Empty() const { return files.empty(); }
    bool Multiple() const { return files.size() > 1; }
    bool Step(int direction) {
        if (!direction || !Multiple()) return false;
        selected = (selected + (direction < 0 ? files.size() - 1 : 1)) % files.size();
        option = false;
        return true;
    }
    void Toggle() {
        if (!Empty()) option = !option;
    }
    bool OptedIn() const { return option; }
    const std::filesystem::path &Current() const { return files.at(selected); }
    std::string Label() const { return Empty() ? std::string{} : Current().generic_string(); }
};
} // namespace pal4::switch_game
