#pragma once
#include <RmlUi/Core.h>
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
namespace pal4::rmlui {
struct AtlasRegion {
    std::string page;
    int x{}, y{}, width{}, height{}, logical_width{}, logical_height{};
    bool mirror{};
};
class AtlasIndex {
    std::string root_;
    std::map<std::string, AtlasRegion> entries_;
    static bool SafePath(std::string_view path) {
        return !path.empty() && path.find("..") == path.npos &&
               path.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./-") ==
                   path.npos;
    }
    static bool OriginalKey(std::string_view key) {
        constexpr std::string_view prefix = "pal4-ui:";
        if (!key.starts_with(prefix))
            return false;
        key.remove_prefix(prefix.size());
        const auto question = key.find('?');
        if (question == key.npos)
            return false;
        const auto member = key.substr(0, question);
        if (!member.starts_with("imagesets/") || !member.ends_with(".png") || !SafePath(member))
            return false;
        key.remove_prefix(question + 1);
        for (int i = 0; i < 5; ++i) {
            const auto comma = key.find(',');
            if ((i < 4) == (comma == key.npos))
                return false;
            const auto field = key.substr(0, comma);
            int value{};
            const auto parsed = std::from_chars(field.data(), field.data() + field.size(), value);
            if (field.empty() || parsed.ec != std::errc{} || parsed.ptr != field.data() + field.size() ||
                value < 0 || ((i == 2 || i == 3) && value == 0) || (i == 4 && value != 0))
                return false;
            if (comma != key.npos)
                key.remove_prefix(comma + 1);
        }
        return true;
    }

public:
    void Load(std::string root, std::string_view text) {
        root_ = std::move(root);
        entries_.clear();
        while (!text.empty()) {
            const auto end = text.find('\n');
            auto line = text.substr(0, end);
            text = end == text.npos ? std::string_view{} : text.substr(end + 1);
            if (!line.empty() && line.back() == '\r')
                line.remove_suffix(1);
            if (line.empty())
                continue;
            std::string_view f[8];
            for (int i = 0; i < 8; ++i) {
                auto p = line.find('\t');
                if ((i < 7) == (p == line.npos))
                    throw std::runtime_error("invalid UI atlas index fields");
                f[i] = line.substr(0, p);
                if (p != line.npos)
                    line.remove_prefix(p + 1);
            }
            const bool original = OriginalKey(f[0]);
            const bool sprite = (f[0].starts_with("sprites/") || f[0].starts_with("skins/") ||
                                 f[0].starts_with("buttons/") || f[0].starts_with("toolbar/")) &&
                                SafePath(f[0]) && f[0].ends_with(".tga");
            constexpr std::string_view prefix = "sprites/atlas-";
            if ((!original && !sprite) || !f[1].starts_with(prefix) || !f[1].ends_with(".tga") ||
                f[1].size() <= prefix.size() + 4 ||
                f[1].find_first_not_of("0123456789", prefix.size()) != f[1].size() - 4)
                throw std::runtime_error("invalid UI atlas index path");
            AtlasRegion a;
            a.page = root_ + std::string(f[1]);
            int* values[] = {&a.x, &a.y, &a.width, &a.height, &a.logical_width, &a.logical_height};
            for (int i = 0; i < 6; ++i) {
                auto r = std::from_chars(f[i + 2].data(), f[i + 2].data() + f[i + 2].size(), *values[i]);
                if (r.ec != std::errc{} || r.ptr != f[i + 2].data() + f[i + 2].size() || *values[i] <= 0 ||
                    *values[i] > 16384)
                    throw std::runtime_error("invalid UI atlas dimensions");
            }
            if (!entries_.emplace(std::string(f[0]), std::move(a)).second)
                throw std::runtime_error("duplicate UI atlas key");
        }
    }
    std::optional<AtlasRegion> Find(std::string_view source) const {
        bool mirror = false;
        std::string key(source);
        if (key.starts_with(root_))
            key.erase(0, root_.size());
        if (key.starts_with("pal4-ui:") && key.ends_with(",1") && std::count(key.begin(), key.end(), ',') == 4) {
            key.back() = '0';
            mirror = true;
        }
        const auto i = entries_.find(key);
        if (i == entries_.end())
            return {};
        auto result = i->second;
        result.mirror = mirror;
        return result;
    }
};
class AtlasIndexSource {
public:
    virtual ~AtlasIndexSource() = default;
    virtual const AtlasIndex& UiAtlasIndex() const = 0;
};
inline std::optional<AtlasRegion> FindAtlasRegion(std::string_view source) {
    auto* provider = dynamic_cast<AtlasIndexSource*>(Rml::GetSystemInterface());
    return provider ? provider->UiAtlasIndex().Find(source) : std::nullopt;
}
inline void ValidateAtlasRegion(const AtlasRegion& a, int width, int height) {
    // Require the extruded border on all sides, even for the last sprite.
    if (width > 4096 || height > 4096 || a.x < 1 || a.y < 1 || a.width <= 0 || a.height <= 0 ||
        std::int64_t(a.x) + a.width >= width || std::int64_t(a.y) + a.height >= height)
        throw std::runtime_error("UI atlas region outside page");
}
} // namespace pal4::rmlui
