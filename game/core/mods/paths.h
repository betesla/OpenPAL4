#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace pal4::mods {
inline std::string fold(std::string_view path) {
    std::string key(path);
    for (char& c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return key;
}
// Format 1 uses a portable ASCII namespace. Display text and contents are UTF-8.
// No path aliasing through Windows device names, Unicode or normalization.
inline bool portable_path(std::string_view path) {
    if (path.empty() || path.size() > 240 || path.back() == '/') return false;
    while (!path.empty()) {
        auto part = path.substr(0, path.find('/'));
        if (part.empty() || part.size() > 100 || part.front() == '.' || part.back() == '.' ||
            part.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != part.npos)
            return false;
        auto stem = fold(part.substr(0, part.find('.')));
        if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
            (stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) &&
             stem.back() >= '0' && stem.back() <= '9')) return false;
        if (part.size() == path.size()) return true;
        path.remove_prefix(part.size()+1);
    }
    return false;
}
} // namespace pal4::mods
