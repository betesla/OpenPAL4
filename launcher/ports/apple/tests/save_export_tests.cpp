#include "launcher/core/import/save_export.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace pal4::launcher;
namespace fs = std::filesystem;
void Expect(bool ok, const char *what) {
    if (!ok)
        throw std::runtime_error(what);
}
void Reject(const DataLocations &locations, const DataProgress &progress = {}) {
    std::ostringstream out;
    try {
        ExportSavePackage(locations, out, progress);
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("unexpected export success");
}
std::string Read(const fs::path &file) {
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
void Run(const fs::path &root) {
    const auto dir = root / "save", restored = root / "restored";
    DataLocations source{root, dir};
    Reject(source);
    fs::create_directories(dir / ".resume");
    std::ofstream(dir / ".resume/1.dat") << "resume";
    std::ofstream(dir / "readme.txt") << "other";
    std::ofstream(dir / "12345.dat") << "invalid";
    std::ofstream(dir / "12.bmp") << "orphan";
    Reject(source);
    std::ofstream(dir / "0007.DAT") << "game";
    std::ofstream(dir / "07.PnG") << "preview";
    std::ofstream(dir / "7.jpg") << "";
    std::ofstream(dir / "7.dat") << "duplicate";
    Reject(source);
    fs::remove(dir / "7.dat");
    std::ofstream(dir / "0.dat") << "";
    Reject(source);
    const std::string large(131075, 'a');
    std::ofstream(dir / "0.dat") << large;
    std::error_code ignored;
    fs::create_symlink(dir / "readme.txt", dir / "8.dat", ignored);
    Reject(source, [](auto, auto) { return false; });
    std::stringstream package;
    std::uint64_t last{}, size{};
    ExportSavePackage(source, package, [&](auto done, auto total) {
        Expect(last <= done && done <= total && (!size || size == total), "progress");
        last = done;
        size = total;
        return true;
    });
    Expect(last == size && size, "incomplete progress");
    Expect(package.str().find("OPENPAL4-SAVE-1\n") != std::string::npos, "wrong manifest");
    const auto result = ImportSavePackage({root, restored}, package, false);
    Expect(result.savedSlots == 2 && !result.skippedSlots, "slots");
    Expect(Read(restored / "7.dat") == "game" && Read(restored / "7.png") == "preview" &&
               Read(restored / "0.dat") == large, "round trip");
    Expect(std::distance(fs::directory_iterator(restored), fs::directory_iterator{}) == 3, "extra files");
    Expect(Read(dir / "0007.DAT") == "game" && Read(dir / "07.PnG") == "preview" &&
               Read(dir / ".resume/1.dat") == "resume", "changed source");
    Reject(source, [&](auto done, auto total) {
        if (done * 2 == total)
            std::ofstream(dir / "0007.DAT") << "edit";
        return true;
    });
}
}

int main() {
    const auto dir = fs::temp_directory_path() /
        ("pal4-export-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir))
        return 1;
    try {
        Run(dir);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        fs::remove_all(dir);
        return 1;
    }
    fs::remove_all(dir);
}
