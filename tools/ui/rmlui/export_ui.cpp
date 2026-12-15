#include "core/resources/package.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Export selected directories from a user-supplied archive. No game resources
// are embedded in the tool; the historical default directories are UI-only.
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        if (argc < 3) throw std::invalid_argument("usage: pal4-rmlui-export archive.cpk output-directory [archive-directory ...] | archive.cpk --list-leaves | archive.cpk --list-entries");
        std::vector<std::string> directories;
        if (argc == 3) {
            directories = {"layouts", "imagesets", "fonts", "schemes", "looknfeel", "sequence_images", "", "textures"};
        } else {
            for (int i = 3; i < argc; ++i) {
                std::string directory = std::filesystem::path(argv[i]).string();
                std::replace(directory.begin(), directory.end(), '\\', '/');
                const std::filesystem::path relative(directory);
                if (directory.empty() || relative.has_root_path() || directory.find(':') != std::string::npos)
                    throw std::invalid_argument("unsafe CPK directory");
                for (const auto& component : relative)
                    if (component == ".." || component == ".")
                        throw std::invalid_argument("unsafe CPK directory");
                directories.push_back(std::move(directory));
            }
        }
        std::ifstream input(std::filesystem::path(argv[1]), std::ios::binary);
        pal4::portable::PackageReader package(input);
        if (argc == 3 && std::filesystem::path(argv[2]) == "--list-leaves") {
            for (const auto& name : package.ListFiles()) std::cout << name << '\n';
            return 0;
        }
        if (argc == 3 && std::filesystem::path(argv[2]) == "--list-entries") {
            for (const auto& entry : package.ListEntries())
                std::cout << entry.hash << '\t' << entry.parent_hash << '\t'
                          << (entry.directory ? "directory" : "file") << '\t'
                          << std::quoted(entry.name) << '\n';
            return 0;
        }
        const auto destination = std::filesystem::absolute(argv[2]);
        std::size_t count{};
        std::set<std::string> exported;
        for (const auto& name : package.ListFiles()) {
            // ListFiles stores leaf names, whereas the CPK index uses full paths.
            if (name.empty() || name.find_first_of("/\\:") != std::string::npos || name == "..")
                throw std::runtime_error("unsafe CPK leaf name");
            for (const auto& directory : directories) {
                std::string member = directory.empty() ? name : directory + "/" + name;
                std::replace(member.begin(), member.end(), '/', '\\');
                if (!package.Find(member)) continue;
                if (!exported.insert(member).second) continue;
                const auto path = destination / directory / name;
                std::filesystem::create_directories(path.parent_path());
                std::ofstream output(path, std::ios::binary);
                package.CopyTo(member, output);
                if (!output) throw std::runtime_error("UI export write failed");
                ++count;
            }
        }
        std::cout << "Exported " << count << " archive members\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
