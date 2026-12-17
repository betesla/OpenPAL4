#include "launcher.h"
#include "launch_policy.h"
#include "launcher_tap.h"
#include "touch_screen.h"
#include "switch_update.h"
#include "switch_data_import.h"
#include "../../core/launcher/launcher_flow.h"
#include <switch.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef PAL4_SWITCH_UPDATE_REPO
#define PAL4_SWITCH_UPDATE_REPO ""
#endif
#ifndef PAL4_SWITCH_VERSION
#define PAL4_SWITCH_VERSION "0.1.2"
#endif

namespace pal4::switch_game {
namespace {
constexpr int W = touchWidth, H = touchHeight;
constexpr const char *settings = "sdmc:/switch/pal4-vulkan/launcher-settings.txt";
void BootLog(const char *message) {
    std::ofstream("sdmc:/switch/pal4-vulkan/boot.log", std::ios::app) << message << '\n';
}
struct Screen {
    Framebuffer fb{};
    FT_Library library{};
    FT_Face font{}, fallback{};
    bool pl{};
    std::vector<std::uint32_t> pixels = std::vector<std::uint32_t>(W * H, 0xff101521);
    Screen() {
        if (R_FAILED(plInitialize(PlServiceType_User)))
            return;
        pl = true;
        PlFontData face{}, standard{};
        if (R_FAILED(plGetSharedFontByType(&face, PlSharedFontType_ChineseSimplified)) ||
            R_FAILED(plGetSharedFontByType(&standard, PlSharedFontType_Standard)) ||
            FT_Init_FreeType(&library) ||
            FT_New_Memory_Face(library, static_cast<const FT_Byte *>(face.address), face.size, 0, &font) ||
            FT_New_Memory_Face(library, static_cast<const FT_Byte *>(standard.address), standard.size, 0,
                               &fallback))
            return;
        BootLog("fonts ready");
        if (R_FAILED(framebufferCreate(&fb, nwindowGetDefault(), W, H, PIXEL_FORMAT_RGBA_8888, 2)))
            return;
        if (R_FAILED(framebufferMakeLinear(&fb))) {
            framebufferClose(&fb);
            return;
        }
    }
    ~Screen() {
        if (fb.has_init)
            framebufferClose(&fb);
        if (font)
            FT_Done_Face(font);
        if (fallback)
            FT_Done_Face(fallback);
        if (library)
            FT_Done_FreeType(library);
        if (pl)
            plExit();
    }
    bool ready() const { return fb.has_init && font && fallback; }
    void rect(int x, int y, int w, int h, std::uint32_t color) {
        for (int yy = std::max(y, 0); yy < std::min(y + h, H); ++yy)
            for (int xx = std::max(x, 0); xx < std::min(x + w, W); ++xx)
                pixels[yy * W + xx] = color;
    }
    static std::uint32_t codepoint(const std::string &s, std::size_t &i) {
        unsigned c = static_cast<unsigned char>(s[i++]);
        if (c < 128)
            return c;
        int n = (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : 0;
        c &= n == 1 ? 31 : n == 2 ? 15 : n == 3 ? 7 : 127;
        while (n-- && i < s.size()) {
            unsigned b = static_cast<unsigned char>(s[i]);
            if ((b & 0xc0) != 0x80)
                break;
            ++i;
            c = (c << 6) | (b & 63);
        }
        return c;
    }
    void text(int x, int y, std::string s, int size, std::uint32_t color, int maxWidth = 1100, int maxLines = 1,
              int skip = 0) {
        FT_Set_Pixel_Sizes(font, 0, size);
        FT_Set_Pixel_Sizes(fallback, 0, size);
        const int left = x;
        int line = 0;
        for (std::size_t i = 0; i < s.size();) {
            auto c = codepoint(s, i);
            if (c == '\r')
                continue;
            if (c == '\n') {
                x = left;
                ++line;
                continue;
            }
            FT_Face f = FT_Get_Char_Index(font, c) ? font : fallback;
            if (FT_Load_Char(f, c, FT_LOAD_RENDER))
                continue;
            auto *g = f->glyph;
            const int advance = static_cast<int>(g->advance.x >> 6);
            if (x + advance > left + maxWidth) {
                x = left;
                ++line;
            }
            if (line >= skip + maxLines)
                break;
            if (line >= skip) {
                int px = x + g->bitmap_left, py = y + (line - skip) * (size + 9) + size - g->bitmap_top;
                for (unsigned a = 0; a < g->bitmap.rows; ++a)
                    for (unsigned b = 0; b < g->bitmap.width; ++b) {
                        int xx = px + static_cast<int>(b), yy = py + static_cast<int>(a);
                        if (xx < 0 || xx >= W || yy < 0 || yy >= H)
                            continue;
                        auto alpha = g->bitmap.buffer[a * g->bitmap.pitch + b];
                        auto old = pixels[yy * W + xx];
                        std::uint32_t v = 0xff000000;
                        for (int shift : {0, 8, 16})
                            v |= (((old >> shift & 255) * (255 - alpha) + (color >> shift & 255) * alpha) / 255)
                                 << shift;
                        pixels[yy * W + xx] = v;
                    }
            }
            x += advance;
        }
    }
    bool present() {
        u32 stride{};
        auto *dst = static_cast<unsigned char *>(framebufferBegin(&fb, &stride));
        if (!dst)
            return false;
        for (int y = 0; y < H; ++y)
            std::memcpy(dst + y * stride, pixels.data() + y * W, W * 4);
        framebufferEnd(&fb);
        return true;
    }
};
struct Worker {
    std::thread thread;
    std::mutex mutex;
    std::atomic<std::uint64_t> done{}, total{};
    std::atomic<bool> complete{}, cancelled{};
    std::string error;
    DataImportResult result{};
    ~Worker() {
        cancelled = true;
        if (thread.joinable())
            thread.join();
    }
    void start(std::filesystem::path path, bool savesOnly, bool option) {
        complete = false;
        cancelled = false;
        done = 0;
        total = 0;
        {
            std::lock_guard lock(mutex);
            error.clear();
            result = {};
        }
        thread = std::thread([this, path = std::move(path), savesOnly, option] {
            try {
                const auto progress = [this](auto a, auto b) {
                    done = a;
                    total = b;
                    return !cancelled.load();
                };
                auto r = savesOnly ? ImportSavePackage(path, option, progress)
                                   : ImportDataPackage(path, option, progress);
                std::lock_guard lock(mutex);
                result = r;
            } catch (const std::exception &e) {
                std::lock_guard lock(mutex);
                error = e.what();
            }
            complete = true;
        });
    }
};
} // namespace
int RunLauncher(bool network, bool &performanceMode, const char *executable) {
    Screen screen;
    if (!screen.ready()) {
        BootLog("font or framebuffer unavailable");
        consoleInit(nullptr);
        std::printf("PAL4 launcher: system font unavailable.\n%s\nA: start game    B: exit\n",
                    DataReady() ? "Game data found." : "Game data missing; import on another device.");
        PadState pad;
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad);
        int choice = 1;
        while (appletMainLoop()) {
            padUpdate(&pad);
            const auto keys = padGetButtonsDown(&pad);
            if (keys & HidNpadButton_B)
                break;
            if ((keys & HidNpadButton_A) && DataReady()) {
                choice = 0;
                break;
            }
            consoleUpdate(nullptr);
        }
        consoleExit(nullptr);
        return choice;
    }
    BootLog("framebuffer ready");
    std::filesystem::create_directories("sdmc:/switch/pal4-vulkan");
    {
        std::ifstream input(settings);
        int mode{};
        if (input >> mode)
            performanceMode = mode == 1;
    }
    // Only replace the exact NRO that launched us. NSP and unknown argv paths
    // may check releases, but must not overwrite an unrelated installation.
    const std::string actual = executable ? executable : "";
    launcher::Flow flow;
    switch_update::Client updater(PAL4_SWITCH_UPDATE_REPO, PAL4_SWITCH_VERSION,
                                  actual == playerPath ? actual : std::string{});
    Worker worker;
    bool checking = false, downloading = false, includeSaves = false, overwriteSaves = false;
    int focus = 0, mode = 0, scroll = 0;
    std::vector<std::filesystem::path> packages;
    std::size_t selected = 0;
    std::string status;
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    // Never treat the press that opened the HOME icon / old Play button
    // as a second confirmation of the first item on the new screen.
    padUpdate(&pad);
    bool presented = false;
    TouchScreen touchscreen;
    while (appletMainLoop()) {
        padUpdate(&pad);
        auto keys = presented ? padGetButtonsDown(&pad) : 0;
        const auto tap = touchscreen.poll();
        const auto busy = flow.State().phase == launcher::Phase::Importing ||
                          flow.State().phase == launcher::Phase::Downloading;
        // Hit-test the page actually displayed, before asynchronous completion
        // can switch to a new page. Physical buttons take priority.
        if (presented && tap && !keys) {
            const auto hit = LauncherTap(*tap, mode, busy, !packages.empty());
            if (hit.row >= 0) focus = hit.row;
            switch (hit.action) {
            case TapAction::confirm: keys = HidNpadButton_A; break;
            case TapAction::back: keys = HidNpadButton_B; break;
            case TapAction::toggle: keys = HidNpadButton_X; break;
            case TapAction::previous: keys = HidNpadButton_Up; break;
            case TapAction::next: keys = HidNpadButton_Down; break;
            case TapAction::quality: keys = HidNpadButton_Right; break;
            case TapAction::none: break;
            }
        }
        const auto snap = updater.snapshot();
        if (checking && snap.phase != switch_update::Phase::checking) {
            checking = false;
            const bool applied = flow.FinishCheck({snap.versionName, snap.releaseNotes, snap.total},
                                                  snap.updateAvailable, snap.error);
            if (applied)
                status = !snap.error.empty()
                             ? snap.error
                             : (snap.updateAvailable ? "发现新版本，可查看更新说明" : "已是最新版本");
        }
        if (downloading) {
            flow.ReportProgress(snap.received, snap.total);
            if (snap.phase == switch_update::Phase::ready_to_install) {
                downloading = false;
                flow.FinishDownload();
                mode = 4;
                keys = 0;
            } else if (snap.phase == switch_update::Phase::error) {
                downloading = false;
                flow.FinishDownload(snap.error);
                status = snap.error;
                mode = 0;
            }
        }
        if (worker.complete && flow.State().phase == launcher::Phase::Importing) {
            worker.thread.join();
            std::lock_guard lock(worker.mutex);
            flow.FinishImport(worker.error);
            status = worker.error.empty() ? ("导入完成，存档导入 " + std::to_string(worker.result.savedSlots) +
                                             "，保留 " + std::to_string(worker.result.skippedSlots))
                                          : worker.error;
            worker.error.clear();
            worker.complete = false;
            mode = 0;
            keys = 0;
        } else if (flow.State().phase == launcher::Phase::Importing)
            flow.ReportProgress(worker.done, worker.total);
        if (mode == 0 && (keys & (HidNpadButton_Up | HidNpadButton_Down)))
            focus = (focus + ((keys & HidNpadButton_Up) ? 5 : 1)) % 6;
        if (mode == 1 && (keys & HidNpadButton_Down))
            scroll = std::min(scroll + 1, 1200);
        if (mode == 1 && (keys & HidNpadButton_Up))
            scroll = std::max(0, scroll - 1);
        if ((mode == 2 || mode == 5) && !packages.empty() && (keys & (HidNpadButton_Up | HidNpadButton_Down)))
            selected = (selected + ((keys & HidNpadButton_Up) ? packages.size() - 1 : 1)) % packages.size();
        if (mode == 2 && (keys & HidNpadButton_X))
            includeSaves = !includeSaves;
        if (mode == 5 && (keys & HidNpadButton_X))
            overwriteSaves = !overwriteSaves;
        if (mode == 3 && (keys & (HidNpadButton_Left | HidNpadButton_Right))) {
            performanceMode = !performanceMode;
            std::ofstream out(settings);
            out << (performanceMode ? 1 : 0);
        }
        if (mode == 0 && focus == 1 && (keys & HidNpadButton_X) && !checking && network &&
            *PAL4_SWITCH_UPDATE_REPO && flow.BeginCheck()) {
            checking = updater.startCheck();
            if (!checking)
                flow.FinishCheck({}, false, "无法启动检查");
        }
        if (keys & HidNpadButton_B) {
            if (flow.State().phase == launcher::Phase::Importing) {
                worker.cancelled = true;
                status = "正在取消导入…";
            } else if (flow.State().phase == launcher::Phase::Downloading) {
                updater.cancel();
                status = "正在取消下载…";
            }
            if (mode == 1)
                flow.DismissDetails();
            if (mode == 4) {
                updater.cancel();
                flow.CancelInstall();
                status = "已取消安装";
            }
            if (mode == 6)
                mode = 5;
            else if (mode)
                mode = 0;
        }
        if ((keys & HidNpadButton_A) && !(keys & HidNpadButton_B) &&
            flow.State().phase != launcher::Phase::Importing &&
            flow.State().phase != launcher::Phase::Downloading) {
            if (mode == 0 && focus == 0) {
                if (DataReady()) {
                    updater.cancel();
                    return 0;
                }
                status = "游戏数据或界面资源不完整，请导入 .pal4data";
            } else if (mode == 0 && focus == 1) {
                if (flow.State().available && snap.phase == switch_update::Phase::available &&
                    flow.ShowUpdateDetails()) {
                    mode = 1;
                    scroll = 0;
                } else if (!checking && network && *PAL4_SWITCH_UPDATE_REPO && flow.BeginCheck()) {
                    checking = updater.startCheck();
                    if (!checking)
                        flow.FinishCheck({}, false, "无法启动检查");
                } else if (!network || !*PAL4_SWITCH_UPDATE_REPO)
                    status = "网络不可用或更新仓库未配置";
            } else if (mode == 0 && focus == 2) {
                packages = FindDataPackages();
                selected = 0;
                includeSaves = false;
                mode = 2;
            } else if (mode == 0 && focus == 3) {
                packages = FindSavePackages();
                selected = 0;
                overwriteSaves = false;
                mode = 5;
            } else if (mode == 0 && focus == 4)
                mode = 3;
            else if (mode == 0 && focus == 5 && flow.State().phase != launcher::Phase::Importing &&
                     flow.State().phase != launcher::Phase::Downloading) {
                updater.cancel();
                return 1;
            } else if (mode == 1 && flow.BeginDownload()) {
                downloading = updater.startDownload();
                if (!downloading)
                    flow.FinishDownload("无法开始下载");
                mode = 0;
            } else if (mode == 2 && !packages.empty() && flow.BeginImport(includeSaves)) {
                worker.start(packages[selected], false, includeSaves);
                mode = 0;
            } else if (mode == 5 && !packages.empty() && overwriteSaves) {
                mode = 6;
            } else if (mode == 5 && !packages.empty() && flow.BeginImport(false)) {
                worker.start(packages[selected], true, false);
                mode = 0;
            } else if (mode == 6 && !packages.empty() && overwriteSaves && flow.BeginImport(true)) {
                worker.start(packages[selected], true, true);
                mode = 0;
            } else if (mode == 4) {
                status = updater.installAndRestart();
                if (status.empty())
                    return 2;
                flow.CancelInstall();
                mode = 0;
            }
        }
        screen.rect(0, 0, W, H, 0xff151510);
        screen.text(70, 38, "仙剑奇侠传四", 34, 0xfffbf5f0);
        screen.text(72, 86, std::string("VULKAN   ") + PAL4_SWITCH_VERSION, 18, 0xffcbe466);
        if (mode == 0) {
            const char *names[] = {"启动游戏", "检查更新", "导入游戏数据", "导入存档", "设置", "退出"};
            const char *desc[] = {"进入游戏主菜单",         "A 查看更新，X 手动重新检查",
                                  "从 SD 卡选择 .pal4data", "从 SD 卡选择 .pal4save",
                                  "画质预设及性能设置",     "返回 HOME"};
            for (int i = 0; i < 6; ++i) {
                const auto row = MenuRow(i);
                const int y = row.y;
                screen.rect(row.x, y, row.w, row.h, i == focus ? 0xff453b21 : 0xff3b291e);
                screen.text(91, y + 6, names[i], 23, i == focus ? 0xffcbe466 : 0xfffbf5f0);
                screen.text(93, y + 36, desc[i], 15, 0xffcebaad);
            }
            if (flow.State().available && snap.phase == switch_update::Phase::available)
                screen.text(940, 210, "↓ 有新版本", 21, 0xffcbe466, 250);
        } else if (mode == 1) {
            screen.text(72, 140, "发现新版本 " + flow.State().update.version, 27, 0xffcbe466);
            screen.text(72, 185,
                        "安装包大小 " + std::to_string(flow.State().update.size / 1024 / 1024) + " MiB", 19,
                        0xffcebaad);
            screen.text(72, 220, "更新说明", 22, 0xfffbf5f0);
            screen.text(72, 255, flow.State().update.notes.empty() ? "暂无更新说明" : flow.State().update.notes,
                        20, 0xfffbf5f0, 1050, 11, scroll);
        } else if (mode == 2 || mode == 5) {
            const bool saves = mode == 5;
            screen.text(72, 145, saves ? "导入存档" : "导入游戏数据", 27, 0xffcbe466);
            if (packages.empty())
                screen.text(72, 215, saves ? "SD 卡未发现 .pal4save" : "SD 卡未发现 .pal4data", 21, 0xfffbf5f0);
            else
                screen.text(72, 215, packages[selected].filename().string(), 21, 0xfffbf5f0);
            if (!packages.empty()) {
                const bool checked = saves ? overwriteSaves : includeSaves;
                screen.text(Option.x, Option.y + 14, std::string(checked ? "[已选] " : "[未选] ") +
                    (saves ? "覆盖已有存档（会备份）" : "同时导入存档") + "   X 切换", 21, 0xfffbf5f0);
            }
        } else if (mode == 3) {
            screen.text(72, 145, "画质预设", 27, 0xffcbe466);
            screen.text(Quality.x, Quality.y + 15, performanceMode ? "性能优先：关闭阴影" : "原画质：保留阴影", 22, 0xfffbf5f0);
            screen.text(72, 280, "点按画质或按左右键切换并保存", 20, 0xffcebaad);
        } else if (mode == 4) {
            screen.text(72, 145, "更新已下载并验证", 27, 0xffcbe466);
        } else if (mode == 6) {
            screen.text(72, 145, "确认覆盖已有存档？", 27, 0xffcbe466);
            screen.text(72, 215, "同槽旧存档及预览会先备份，再导入新存档。", 21, 0xfffbf5f0);
            screen.text(72, 260, "请确认选择的存档包：", 20, 0xffcebaad);
            if (!packages.empty())
                screen.text(72, 300, packages[selected].filename().string(), 20, 0xfffbf5f0);
        }
        const auto action = [&](HitBox box, const char *label) {
            screen.text(box.x, box.y + 13, label, 21, 0xffcbe466, box.w);
        };
        const auto &view = flow.State();
        if (view.phase == launcher::Phase::Downloading || view.phase == launcher::Phase::Importing) {
            const auto pct = view.total ? std::min<std::uint64_t>(100, view.done * 100 / view.total) : 0;
            screen.text(70, 605,
                        std::string(view.phase == launcher::Phase::Importing ? "正在导入 " : "正在下载 ") +
                            std::to_string(pct) + "%",
                        19, 0xffcbe466);
            action(Back, "B 取消");
        } else if (mode != 0) {
            action(Back, "B 返回");
            if (mode == 1 || ((mode == 2 || mode == 5) && packages.size() > 1)) {
                action(Prev, mode == 1 ? "上翻" : "上一个文件");
                action(Next, mode == 1 ? "下翻" : "下一个文件");
            }
            if (mode == 1) action(Accept, "A 更新");
            if ((mode == 2 || mode == 5) && !packages.empty()) action(Accept, "A 导入");
            if (mode == 4) action(Accept, "A 安装更新并重启");
            if (mode == 6) action(Replace, "A 确认覆盖并备份");
        } else if (checking)
            screen.text(70, 605, "正在检查更新…", 19, 0xffcbe466);
        else if (!status.empty())
            screen.text(70, 605, status, 18, 0xffcebaad, 1100, 2);
        if (screen.present() && !presented) {
            presented = true;
            std::ofstream("sdmc:/switch/pal4-vulkan/boot.log", std::ios::app)
                << "Chinese launcher " PAL4_SWITCH_VERSION " presented; path=" << actual << '\n';
            if (network && *PAL4_SWITCH_UPDATE_REPO && flow.BeginCheck()) {
                checking = updater.startCheck();
                if (!checking)
                    flow.FinishCheck({}, false, "无法启动检查");
            }
        }
        svcSleepThread(33000000);
    }
    return 1;
}
} // namespace pal4::switch_game
