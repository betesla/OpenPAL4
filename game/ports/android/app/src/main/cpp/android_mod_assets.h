#pragma once
#include <filesystem>
#include <string>
#include "app/sdl/player_host.h"

namespace pal4::mods {
struct EngineTrial {
    std::string nonce,lockSha256;
    bool probeOnly{};
};
// Runs exactly one signed configuration on the SDL owner thread.
int RunAndroidMods(const std::filesystem::path& root, bool skipOnce, int argc, char** argv,
                   sdl_game::PlayerHost& host, sdl_game::RunPlayer run);
int RunAndroidSlot(const std::filesystem::path& root, bool skipOnce, int argc, char** argv,
                   sdl_game::PlayerHost& host, sdl_game::RunPlayer run,const EngineTrial* trial);
}
