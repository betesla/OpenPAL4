#include "import_contract.h"
#include "plan.h"
#include "seed.h"
#include <iostream>
#include <sstream>
#include <thread>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace fs = std::filesystem;
using namespace pal4::switch_game::bench;

#ifdef __SWITCH__
// Only this standalone developer NRO reads jobs. No network listener, arbitrary
// target path, console command or overwrite of the normal HOME/player entry.
int main() {
    consoleInit(nullptr);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad{};
    padInitializeDefault(&pad);
    const fs::path base(root);
    std::cout << "OpenPAL4 Switch QA  |  + exit\nWaiting for SD test request.\n" << std::flush;
    consoleUpdate(nullptr);
    std::ofstream(base / "status.txt") << "ready nextload=" << envHasNextLoad()
        << " applet=" << appletGetAppletType() << '\n';
    bool resumePlan = true;
    if (R_SUCCEEDED(romfsInit())) {
        try {
            SeedPlan("romfs:/", base);
        } catch (const std::exception &e) {
            resumePlan = false;
            std::cout << "FAIL " << e.what() << std::endl;
            std::ofstream(base / "status.txt", std::ios::app) << "FAIL " << e.what() << '\n';
        }
        romfsExit();
    }
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
        svcSleepThread(150000000);
        const auto request = base / "request.txt";
        std::string op, name;
        bool started = false;
        try {
            if (std::ifstream(request) >> op >> name) {
                if (!fs::remove(request)) continue;
                resumePlan = false;
            } else {
                if (!resumePlan) continue;
                resumePlan = false;
                std::ostringstream summary;
                const bool pending = NextCase(base, op, name, summary);
                std::cout << summary.str() << std::flush;
                // The host can follow all checkpoints with a single small
                // read. Nothing here runs during a player's timed interval.
                std::ofstream status(base / "status.txt", std::ios::app);
                status << summary.str();
                if (!pending) continue;
                status << "next " << op << ' ' << name << '\n';
            }
            if (!ValidName(name) || fs::exists(base / (name + ".txt")))
                throw std::runtime_error("invalid or reused case name");
            std::cout << op << ' ' << name << std::endl;
            if (op == "exit") break;
            std::ofstream report(base / (name + ".txt"), std::ios::trunc);
            if (!report) throw std::runtime_error("cannot create QA report");
            started = true;
            if (op == "import") {
                // Match the launcher's worker thread and stack limits on libnx.
                std::string failure;
                std::thread worker([&] {
                    try { CheckImport(base / "cases" / name, report); }
                    catch (const std::exception &e) { failure = e.what(); }
                });
                worker.join();
                if (!failure.empty()) throw std::runtime_error(failure);
                report << "OK\n";
                std::cout << "Import passed.\n";
                resumePlan = true;
            } else if (op == "run" || op == "base" || op == "reload") {
                const char *target = op == "run" ? player : (op == "base" ? baseline : hub);
                u64 application{};
                if (op != "reload" && R_SUCCEEDED(svcGetInfo(&application, InfoType_IsApplication,
                                                             CUR_PROCESS_HANDLE, 0)) && !application)
                    throw std::runtime_error("open full-memory hbmenu, not Album applet");
                const auto args = std::string(target) + " " + name;
                if (!envHasNextLoad() || !fs::is_regular_file(target) ||
                    R_FAILED(envSetNextLoad(target, args.c_str())))
                    throw std::runtime_error("next-load unavailable");
                report << "handoff\n";
                break;
            } else throw std::runtime_error("unknown job");
        } catch (const std::exception &e) {
            std::cout << "FAIL " << e.what() << std::endl;
            std::ofstream(base / "status.txt", std::ios::app) << "FAIL " << e.what() << '\n';
            if (started)
                std::ofstream(base / (name + ".txt"), std::ios::app) << "FAIL " << e.what() << '\n';
        }
    }
    consoleExit(nullptr);
}
#else
int main(int argc, char **argv) {
    try {
        if (argc == 4 && std::string_view(argv[1]) == "--seed") {
            SeedPlan(argv[2], argv[3]);
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--next") {
            std::string op, name;
            if (NextCase(argv[2], op, name, std::cout)) std::cout << op << ' ' << name << '\n';
            return 0;
        }
        if (argc != 2) return 2;
        CheckImport(argv[1], std::cout);
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
#endif
