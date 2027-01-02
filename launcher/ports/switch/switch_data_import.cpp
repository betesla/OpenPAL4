#include "launcher/ui/import_error.h"
#include "switch_data_import.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>

namespace pal4::switch_game {
namespace {
namespace fs = std::filesystem;
const launcher::DataLocations locations{"sdmc:/switch/pal4-test/PAL4", "sdmc:/switch/pal4-vulkan/save"};
} // namespace
std::string ReadinessError() { return launcher::i18n::ImportMessage(launcher::DataReadinessError(locations)); }
bool DataReady() noexcept {
    return launcher::DataReady(locations);
}

static std::vector<fs::path> FindPackages(const char *extension) {
    // Never crawl Nintendo or game-data subtrees on a slow SD card.
    std::vector<fs::path> packages;
    for (const fs::path &dir :
         std::array<fs::path, 4>{"sdmc:/", "sdmc:/switch", "sdmc:/switch/pal4-vulkan", locations.root}) {
        std::error_code error;
        for (fs::directory_iterator it(dir, error), end; !error && it != end; it.increment(error)) {
            auto ext = it->path().extension().string();
            for (char &c : ext)
                if (c >= 'A' && c <= 'Z')
                    c = char(c - 'A' + 'a');
            if (ext == extension && fs::is_regular_file(it->symlink_status(error)))
                packages.push_back(it->path());
        }
    }
    std::sort(packages.begin(), packages.end());
    return packages;
}
std::vector<fs::path> FindDataPackages() {
    return FindPackages(".pal4data");
}
std::vector<fs::path> FindSavePackages() {
    return FindPackages(".pal4save");
}

DataImportResult ImportDataPackage(const fs::path &package, bool wantSaves,
                                   const launcher::DataProgress &progress) {
    if (!fs::is_regular_file(fs::symlink_status(package)))
        throw std::runtime_error(std::string(launcher::i18n::Tr("switch.pick_data")));
    std::ifstream in(package, std::ios::binary);
    if (!in)
        throw std::runtime_error(std::string(launcher::i18n::Tr("switch.read_data")));
    return launcher::ImportDataPackage(locations, in, wantSaves, progress);
}
DataImportResult ImportSavePackage(const fs::path &package, bool overwrite,
                                   const launcher::DataProgress &progress) {
    if (!fs::is_regular_file(fs::symlink_status(package)))
        throw std::runtime_error(std::string(launcher::i18n::Tr("switch.pick_save")));
    std::ifstream in(package, std::ios::binary);
    if (!in)
        throw std::runtime_error(std::string(launcher::i18n::Tr("switch.read_save")));
    return launcher::ImportSavePackage(locations, in, overwrite, progress);
}
} // namespace pal4::switch_game
