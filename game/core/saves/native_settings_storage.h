#pragma once
#include <filesystem>
#include <stdexcept>

namespace pal4 {
enum class NativeSettingsStorageKind { player, diagnostic };

// Owns only a diagnostic copy. Player files belong to the game installation.
// No serialization, UI backend, platform window or game-rule dependency.
class NativeSettingsStorage final {
public:
    NativeSettingsStorage(NativeSettingsStorageKind kind,
                          const std::filesystem::path& game_root,
                          const std::filesystem::path& diagnostic_directory = {})
        : directory_(std::filesystem::absolute(game_root.empty() ? "." : game_root).lexically_normal()) {
        if (kind == NativeSettingsStorageKind::player) return;
        if (diagnostic_directory.empty()) throw std::invalid_argument("diagnostic settings directory is required");
        const auto original = directory_ / "pal4.set";
        directory_ = std::filesystem::absolute(diagnostic_directory).lexically_normal();
        if (!std::filesystem::create_directory(directory_))
            throw std::runtime_error("diagnostic settings directory already exists");
        owned_ = true;
        try {
            if (!std::filesystem::copy_file(original, directory_ / "pal4.set"))
                throw std::runtime_error("cannot copy diagnostic settings");
        } catch (...) { (void)Cleanup(); throw; }
    }
    ~NativeSettingsStorage() { (void)Cleanup(); }
    NativeSettingsStorage(const NativeSettingsStorage&) = delete;
    NativeSettingsStorage& operator=(const NativeSettingsStorage&) = delete;
    const std::filesystem::path& Directory() const noexcept { return directory_; }
    bool OwnsCopy() const noexcept { return owned_; }
    bool Cleanup() noexcept {
        if (!owned_) return true;
        std::error_code error;
        std::filesystem::remove(directory_ / "pal4.set", error);
        if (error) return false;
        std::filesystem::remove(directory_, error);
        if (error) return false;
        owned_ = false;
        return true;
    }
private:
    std::filesystem::path directory_;
    bool owned_{};
};
} // namespace pal4
