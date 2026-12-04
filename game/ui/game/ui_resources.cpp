#include "core/resources/game_path.h"
#include "ui/game/ui_resources.h"
#include "core/resources/package.h"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <mutex>
#include <string>

namespace pal4::portable {
namespace {
std::optional<std::string> Member(std::string_view value) {
    if (value.empty() || value.find('\0') != value.npos) return {};
    std::string path(value);
    std::replace(path.begin(), path.end(), '\\', '/');
    std::string folded(path);
    std::transform(folded.begin(), folded.end(), folded.begin(), [](unsigned char c) {
        return c >= 'A' && c <= 'Z' ? char(c + 32) : char(c);
    });
    // Original callers also pass full game paths; only the suffix is a CPK key.
    constexpr std::string_view prefix = "gamedata/ui/";
    if (const auto at = folded.find(prefix); at != folded.npos)
        path.erase(0, at + prefix.size());
    if (path.empty() || path.front() == '/' || path.find(':') != path.npos) return {};
    for (std::size_t at = 0; at < path.size();) {
        const auto end = path.find('/', at);
        const auto part = std::string_view(path).substr(at,
            end == path.npos ? path.size() - at : end - at);
        if (part.empty() || part == "." || part == "..") return {};
        if (end == path.npos) break;
        at = end + 1;
        if (at == path.size()) return {};
    }
    std::replace(path.begin(), path.end(), '/', '\\');
    return path;
}
} // namespace

std::optional<std::vector<std::uint8_t>> ReadUiSaveThumbnail(
    const std::filesystem::path& root, std::string_view member) {
    if (root.empty() || !member.starts_with("save/") || !member.ends_with(".png") ||
        member.size() < 10) return {};
    const auto number = member.substr(5, member.size() - 9);
    unsigned slot{};
    const auto parsed = std::from_chars(number.data(), number.data() + number.size(), slot);
    if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size() || slot >= 100)
        return {};
    std::ifstream file(root / "save" / (std::to_string(slot) + ".png"),
                       std::ios::binary | std::ios::ate);
    if (!file) return {};
    const auto size = file.tellg();
    if (size <= 0 || size > 32 * 1024 * 1024) return {};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) return {};
    return bytes;
}

struct UiResources::Impl {
    std::filesystem::path root;
    std::ifstream stream;
    PackageReader package;
    std::mutex mutex;

    explicit Impl(const std::filesystem::path& game_root)
        : root(AbsoluteGamePath(game_root).lexically_normal()),
          stream(root / "gamedata" / "ui.cpk", std::ios::binary), package(stream) {}
};

UiResources::UiResources(const std::filesystem::path& root) : impl_(std::make_unique<Impl>(root)) {}
UiResources::~UiResources() = default;

std::optional<std::vector<std::uint8_t>> UiResources::Read(std::string_view value) const {
    if (value.starts_with("save/")) return ReadUiSaveThumbnail(impl_->root, value);
    const auto path = Member(value);
    if (!path) return {};
    std::lock_guard lock(impl_->mutex);
    return impl_->package.ReadIfPresent(*path);
}
} // namespace pal4::portable
