#include "launcher/ports/windows/update_install.h"
#include <windows.h>
#include <fstream>

namespace fs = std::filesystem;
namespace pal4::sdl_game::windows {
int RunInstallTest(const fs::path &, const launcher::UpdateManifest &, const fs::path &, DWORD);
}

int wmain(int argc, wchar_t **argv) {
    if (argc == 1) {
        if (GetEnvironmentVariableW(L"OPENPAL4_UPDATE_TEST", nullptr, 0))
            return 2;
        const auto path = fs::absolute(argv[0]).u8string();
        std::ofstream("restarted.tmp", std::ios::binary).write(reinterpret_cast<const char *>(path.data()),
                                                              path.size());
        fs::rename("restarted.tmp", "restarted.txt");
        return 0;
    }
    if (argc != 6)
        return 2;
    pal4::launcher::UpdateManifest manifest;
    manifest.sha256 = fs::path(argv[2]).string();
    manifest.size = std::stoull(argv[3]);
    return pal4::sdl_game::windows::RunInstallTest(argv[1], manifest, argv[4], std::stoul(argv[5]));
}
