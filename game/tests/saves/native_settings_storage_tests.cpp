#include "core/saves/native_settings_storage.h"
#include "ports/windows_rw/config/mod_storage.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
void Check(bool value) { if (!value) throw std::runtime_error("settings storage contract failed"); }
void Write(const std::filesystem::path& path, const char* value) { std::ofstream out(path); out << value; Check(bool(out)); }
std::string Read(const std::filesystem::path& path) { std::ifstream in(path); return {std::istreambuf_iterator<char>(in), {}}; }
}
int main(int argc, char** argv) { try {
    Check(argc == 2);
    const auto run_id = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::absolute(argv[1]) / run_id;
    const auto game = root / "game";
    std::filesystem::create_directories(game);
    Write(game / "pal4.set", "original");
    {
        pal4::NativeSettingsStorage player(pal4::NativeSettingsStorageKind::player, game);
        Check(player.Directory() == game && !player.OwnsCopy());
        Write(player.Directory() / "pal4.set", "player commit");
        Check(player.Cleanup() && Read(game / "pal4.set") == "player commit");
    }
    Check(Read(game / "pal4.set") == "player commit");
    {
        pal4::NativeSettingsStorage diagnostic(pal4::NativeSettingsStorageKind::diagnostic, game, root / "copy");
        Check(diagnostic.OwnsCopy() && Read(diagnostic.Directory() / "pal4.set") == "player commit");
        Write(diagnostic.Directory() / "pal4.set", "diagnostic changes");
        Check(Read(game / "pal4.set") == "player commit");
        Check(diagnostic.Cleanup() && diagnostic.Cleanup());
    }
    Check(!std::filesystem::exists(root / "copy"));
    std::filesystem::create_directories(root / "existing");
    Write(root / "existing/keep", "unrelated");
    bool rejected = false;
    try { pal4::NativeSettingsStorage bad(pal4::NativeSettingsStorageKind::diagnostic, game, root / "existing"); }
    catch (const std::exception&) { rejected = true; }
    Check(rejected && Read(root / "existing/keep") == "unrelated");
    rejected = false;
    try { pal4::NativeSettingsStorage bad(pal4::NativeSettingsStorageKind::diagnostic, root / "missing", root / "failed-copy"); }
    catch (const std::exception&) { rejected = true; }
    Check(rejected && !std::filesystem::exists(root / "failed-copy"));
    const auto& import_id = run_id;
    const auto mod=game / ("mod-" + import_id);
    std::filesystem::create_directories(mod);
    std::filesystem::create_directories(game / "save");
    Write(mod / "config.cfg", "mod config");
    Write(game / "config.cfg", "original config");
    Write(game / "modern-gamepad.ini", "original gamepad");
    Write(game / "save" / "0.dat", "original save");
    Write(game / "save" / "0.png", "original thumbnail");
    Write(game / "save" / "100.dat", "outside player slots");
    pal4::PrepareNativeModStorage(game,mod,import_id);
    Check(Read(mod / "config.cfg") == "mod config" && Read(game / "config.cfg") == "original config");
    Check(Read(mod / "pal4.set") == "player commit" && Read(mod / "modern-gamepad.ini") == "original gamepad");
    Check(Read(mod / "save" / "0.dat") == "original save" && Read(mod / "save" / "0.png") == "original thumbnail");
    Check(!std::filesystem::exists(mod / "save" / "100.dat") && std::filesystem::is_directory(mod / "logs"));
    Write(mod / "pal4.set", "mod settings");
    Write(mod / "save" / "0.dat", "mod save");
    Write(game / "save" / "1.dat", "new original save");
    pal4::PrepareNativeModStorage(game,mod,import_id);
    Check(Read(mod / "pal4.set") == "mod settings" && Read(game / "pal4.set") == "player commit");
    Check(Read(mod / "save" / "0.dat") == "mod save" && Read(game / "save" / "0.dat") == "original save");
    Check(!std::filesystem::exists(mod / "save" / "1.dat"));
    std::cout << "Player persistence, diagnostic ownership and failure cleanup pass\n";
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; } }
