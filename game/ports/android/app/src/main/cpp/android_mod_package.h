#pragma once

#include "core/mods/mods.h"
#include "core/mods/paths.h"

#include <zlib.h>

namespace pal4::mods::android_assets {
namespace fs = std::filesystem;
inline constexpr std::string_view prefix = "actors/palactor/";

inline void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

// Java supplies paths under its private files directory. Check components
// without resolving links, including a replaced library or staging folder.
inline void check_root(const fs::path& root) {
    require(root.is_absolute() && root.filename() == "mods" && root.lexically_normal() == root &&
            fs::is_directory(fs::symlink_status(root)), "Invalid private mods directory");
}

inline void check_file(const fs::path& root, const fs::path& path) {
    const auto relative = path.lexically_relative(root);
    require(path.is_absolute() && !relative.empty() && root / relative == path,
            "Expected a private MOD file");
    auto current = root;
    for (const auto& part : relative) {
        require(part != ".." && part != "." && !part.empty(), "Invalid MOD path");
        current /= part;
        const auto status = fs::symlink_status(current);
        require(current == path ? fs::is_regular_file(status) : fs::is_directory(status),
                "Missing or linked MOD file");
    }
}

inline std::uint32_t word(const char* data) {
    const auto* p = reinterpret_cast<const unsigned char*>(data);
    return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
}

// Verify each distinct compressed member once, including checksum, exact
// length and end of stream. The arena later consumes the original P4Z1 bytes.
inline void verify_blob(const std::string& bytes, std::string_view extension) {
    const auto size = word(bytes.data() + 4);
    std::string raw(size + 1, '\0');
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(bytes.data() + 8));
    stream.avail_in = static_cast<uInt>(bytes.size() - 8);
    stream.next_out = reinterpret_cast<Bytef*>(raw.data());
    stream.avail_out = static_cast<uInt>(raw.size());
    require(inflateInit(&stream) == Z_OK, "Cannot initialize MOD decoder");
    const auto result = inflate(&stream, Z_FINISH);
    const bool complete = result == Z_STREAM_END && !stream.avail_in && stream.total_out == size;
    inflateEnd(&stream);
    require(complete, "Corrupt compressed actor resource");
    raw.resize(size);
    if (extension == ".png")
        require(raw.starts_with("\x89PNG\r\n\x1a\n"), "Invalid actor PNG");
    else if (extension == ".dds")
        require(raw.starts_with("DDS "), "Invalid actor DDS");
    else
        require(size >= 12 && word(raw.data()) == (extension == ".dff" ? 0x10u : 0x1bu)
                && word(raw.data() + 4) <= size - 12, "Invalid actor clump or animation");
}

// Only the actor namespace has an additional device decoder boundary.
// Other declarations and members follow the shared desktop manifest rules.
inline void verify_actors(const Package& package) {
    if (!package.manifest.contains("resources")) return;
    const auto& resources = package.manifest.at("resources");
    std::map<std::string,std::string> checked;
    std::uint64_t expanded = 0;
    for (const auto& [key,value] : resources.items()) {
        if (!key.starts_with(prefix)) continue;
        const auto slash = key.find('/', prefix.size());
        require(key.starts_with(prefix) && slash != key.npos && key.find('/', slash + 1) == key.npos,
                "Only PALActor model directories are supported");
        const auto model = key.substr(prefix.size(), slash - prefix.size());
        require(model.size() <= 64 && model.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == model.npos,
                "Invalid PALActor model name");
        require(key.ends_with(".dff") || key.ends_with(".anm") || key.ends_with(".png") ||
                key.ends_with(".dds"), "Unsupported actor member");
        const auto path = value.get<std::string>();

        const auto& bytes = package.files.at(path);
        require(bytes.starts_with("P4Z1") && bytes.size() >= 9 && bytes.size() <= (32u << 20),
                "Invalid actor resource envelope");
        const auto size = word(bytes.data() + 4);
        expanded += size;
        require(size && size <= (32u << 20) && expanded <= (384u << 20), "Actor resource limit exceeded");
        const auto extension = key.substr(key.size() - 4);
        auto [it, fresh] = checked.emplace(path, extension);
        require(it->second == extension, "Conflicting actor resource types");
        if (fresh) verify_blob(bytes, extension);
    }
    // Whole-rig ownership and completeness are enforced by resolve(), not
    // per extension: unselected versions may legitimately remain installed.
}
} // namespace pal4::mods::android_assets
