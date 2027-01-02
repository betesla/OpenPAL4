#pragma once
#include "launcher/ports/switch/switch_data_import.h"
#include <fstream>
#include <stdexcept>

namespace pal4::switch_game::bench {
// Both the desktop contract and the opt-in NRO use the real SD adapter.
// A case is single-use; never clean up an existing game or save directory.
inline void CheckImport(const std::filesystem::path &sd, std::ostream &log) {
    namespace fs = std::filesystem;
    auto check = [&](bool ok, const char *name) {
        if (!ok) throw std::runtime_error(name);
        log << "PASS " << name << std::endl;
    };
    auto contents = [](const fs::path &path) {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    PackageStore store(sd);
    const auto data = sd / "switch/pal4-test/PAL4";
    const auto save = sd / "switch/pal4-vulkan/save";
    check(!fs::exists(data) && !fs::exists(save), "fresh test tree");
    const auto packs = store.FindDataPackages(), saves = store.FindSavePackages();
    check(packs.size() == 1 && saves.size() == 1, "scan SD and switch, ignore nested packages");
    auto result = store.ImportDataPackage(packs.front(), false);
    check(!result.savedSlots && !fs::exists(save), "data without saves");
    const auto error = store.ReadinessError();
    if (!error.empty()) throw std::runtime_error(error);
    check(store.DataReady() && contents(data / "gamedata/Music/青鸾峰.mp3").size() == 270000,
          "ready, UTF-8 and multi-chunk readback");
    result = store.ImportDataPackage(packs.front(), true);
    check(result.savedSlots == 1 && contents(save / "1.dat") == "old" &&
          contents(save / "1.png") == "old-image", "data with saves and matching resources");
    result = store.ImportDataPackage(packs.front(), true);
    check(!result.savedSlots && result.skippedSlots == 1, "data skips occupied slot");
    const auto backups = save / ".openpal4-save-backups";
    bool cancelled = false;
    try {
        store.ImportSavePackage(saves.front(), true, [&](auto done, auto total) {
            cancelled = done >= total;
            return !cancelled;
        });
        throw std::logic_error("cancellation accepted");
    } catch (const std::runtime_error &) {}
    check(cancelled && !fs::exists(backups) && !fs::exists(save / "2.dat") &&
          contents(save / "1.dat") == "old", "cancel before publish");
    bool rejected = false;
    try {
        store.ImportSavePackage(sd / "bad.bin", true);
    } catch (const std::runtime_error &e) {
        log << "rejected: " << e.what() << std::endl;
        rejected = true;
    }
    check(rejected && !fs::exists(backups) && !fs::exists(save / "2.dat") &&
          contents(save / "1.png") == "old-image", "corrupt save rejected before publish");
    result = store.ImportSavePackage(saves.front(), false);
    check(result.savedSlots >= 1 && result.skippedSlots == 1 && !fs::exists(backups) &&
          contents(save / "1.dat") == "old" && contents(save / "2.dat") == "second",
          "save skip existing, add new");
    const auto count = result.savedSlots + 1;
    result = store.ImportSavePackage(saves.front(), true);
    check(result.savedSlots == count && !result.skippedSlots && contents(save / "1.dat") == "new" &&
          contents(save / "1.png") == "new-image", "save overwrite");
    const auto backup = fs::directory_iterator(backups);
    check(backup != fs::directory_iterator{} && contents(backup->path() / "1.dat") == "old" &&
          contents(backup->path() / "1.png") == "old-image", "original data and image backed up");
    check(!fs::exists(save / ".openpal4-save-stage") && !fs::exists(data / ".openpal4-data-stage") &&
          !fs::exists(data / ".openpal4-data-import-pending"), "no pending/staging files");
    log << "imported_slots=" << count << std::endl;
}
} // namespace pal4::switch_game::bench
