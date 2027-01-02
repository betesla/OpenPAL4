#pragma once
#include "data_manifest.h"

namespace pal4::launcher::data_detail {
inline fs::path Path(Text s) {
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t *>(s.data()), s.size()));
}
inline std::string Filename(const fs::path &p) {
    const auto s = p.filename().u8string();
    return std::string(reinterpret_cast<const char *>(s.data()), s.size());
}
inline fs::file_status Status(const fs::path &path) {
    const auto status = fs::symlink_status(path);
    Check(!fs::is_symlink(status), ImportErrorCode::SymlinkForbidden);
    return status;
}
inline bool Directory(const fs::path &path) {
    const auto status = Status(path);
    Check(!fs::exists(status) || fs::is_directory(status), ImportErrorCode::DirOccupied);
    return fs::is_directory(status);
}
inline void EnsureDirectory(const fs::path &path) {
    if (Directory(path))
        return;
    fs::create_directories(path);
    Check(Directory(path), ImportErrorCode::MkdirFailed);
}

// Resolve case variants left by an existing PC installation, enumerating each
// directory at most once. Do not follow directory links or choose an alias.
class Lookup {
    const DataLocations &locations;
    using Names = std::map<std::string, fs::path>;
    std::map<fs::path, Names> cache;

  public:
    explicit Lookup(const DataLocations &where) : locations(where) {}
    fs::path Child(const fs::path &dir, Text name) {
        auto [folder, newFolder] = cache.try_emplace(dir);
        auto &names = folder->second;
        if (newFolder && Directory(dir))
            for (const auto &entry : fs::directory_iterator(dir)) {
                const auto actual = Filename(entry.path());
                std::string key;
                try {
                    key = ComponentKey(locations, actual, true);
                } catch (const std::runtime_error &) {
                    continue;
                } // unrelated names outside the portable set
                auto [it, inserted] = names.emplace(key, entry.path());
                if (!inserted)
                    it->second.clear();
            }
        const auto found = names.find(ComponentKey(locations, name));
        if (found == names.end())
            return dir / Path(name);
        Check(!found->second.empty(), ImportErrorCode::CaseDuplicate);
        Status(found->second);
        return found->second;
    }
    fs::path Resolve(Text name) {
        auto dir = locations.root;
        for (;;) {
            auto slash = name.find('/');
            dir = Child(dir, name.substr(0, slash));
            if (slash == Text::npos)
                return dir;
            name.remove_prefix(slash + 1);
        }
    }
};
inline bool CompleteUi(const fs::path &dir) {
    if (dir.empty() || !Directory(dir) || !Directory(dir / "layouts"))
        return false;
    for (Text marker : markers) {
        const auto file = dir / Path(marker);
        if (!fs::is_regular_file(Status(file)) || (marker != "font-metrics.txt" && !fs::file_size(file)))
            return false;
    }
    return true;
}
// Publisher used by a validated, receive-only LAN plan. Never replaces a file.
void PublishMissing(const DataLocations &, Manifest &);
} // namespace pal4::launcher::data_detail
