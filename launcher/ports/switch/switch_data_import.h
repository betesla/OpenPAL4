#pragma once
#include "launcher/core/import/data_import.h"
#include <vector>

namespace pal4::switch_game {
using launcher::DataImportResult;

// All paths, including discovery, belong to one SD layout. A device test can
// exercise the actual adapter on a disposable tree without touching live saves.
class PackageStore {
    const std::filesystem::path sd;
    const launcher::DataLocations locations;
    std::vector<std::filesystem::path> FindPackages(const char *extension) const;
    DataImportResult Import(const std::filesystem::path &, bool standalone, bool option,
                            const launcher::DataProgress &) const;
  public:
    explicit PackageStore(const std::filesystem::path &root)
        : sd(root), locations{root / "switch/pal4-test/PAL4", root / "switch/pal4-vulkan/save"} {}
    const launcher::DataLocations &Locations() const { return locations; }
    std::string ReadinessError() const;
    bool DataReady() const noexcept { return launcher::DataReady(locations); }
    std::vector<std::filesystem::path> FindDataPackages() const { return FindPackages(".pal4data"); }
    std::vector<std::filesystem::path> FindSavePackages() const { return FindPackages(".pal4save"); }
    DataImportResult ImportDataPackage(const std::filesystem::path &path, bool saves,
                                       const launcher::DataProgress &progress = {}) const {
        return Import(path, false, saves, progress);
    }
    DataImportResult ImportSavePackage(const std::filesystem::path &path, bool overwrite,
                                       const launcher::DataProgress &progress = {}) const {
        return Import(path, true, overwrite, progress);
    }
};
} // namespace pal4::switch_game
