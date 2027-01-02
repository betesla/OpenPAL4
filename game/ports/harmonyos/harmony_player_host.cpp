// HarmonyOS player host: paths, runtime shader deployment, and process entry.
#include "player_host.h"
#include "launch_options.h"
#include "feedback_upload.h"
#include "feedback_upload_internal.h"
#include "ohos_shaders.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <dlfcn.h>
#include <hilog/log.h>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::sdl_game {
int Run(const LaunchOptions& o, PlayerHost& host);
namespace {
namespace fs = std::filesystem;
#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0xD004200
#define LOG_TAG "PAL4/Host"

fs::path FilesDir() {
    // AssetImporter.ets unpacks PAL4.pal4data into the application filesDir:
    // /data/storage/el2/base/haps/entry/files.
    return fs::path("/data/storage/el2/base/haps/entry/files");
}

class HarmonyPlayerHost final : public PlayerHost {
public:
    bool AcceptArgument(std::string_view arg) const override {
        return arg == "--play";
    }
    PlayerStartupDefaults Defaults() const override {
        PlayerStartupDefaults result;
        const auto root = FilesDir();
        result.data = root / "gamedata";
        result.ui = root / "mods" / "openpal4" / "gamedatas" / "ui";
        result.saves = root / "saves";
        result.logs = root / "logs";
        result.width = 1280;
        result.height = 720;
        result.noShadows = true;
        if (const char* w = std::getenv("PAL4_WIDTH"); w && *w) result.width = std::atoi(w);
        if (const char* h = std::getenv("PAL4_HEIGHT"); h && *h) result.height = std::atoi(h);
        return result;
    }
    fs::path ShaderPath(std::string_view name) const override {
        return FilesDir() / "shaders" / std::string(name);
    }
    void PrepareSaveRoot(const fs::path& root, const fs::path&) const override {
        std::error_code ec;
        fs::create_directories(root / "save", ec);
        // Allow importing a PC save slot 0 with:
        //   hdc file send -b com.pal4.zhaowen 0.dat .../files/0.dat
        //   hdc file send -b com.pal4.zhaowen 0.png .../files/0.png
        // Move it into the engine's save directory on startup without
        // overwriting an existing slot.
        for (const char* ext : {".dat", ".png"}) {
            const auto from = FilesDir() / (std::string("0") + ext);
            const auto to = root / "save" / (std::string("0") + ext);
            ec.clear();
            if (!fs::exists(from, ec) || fs::exists(to, ec)) continue;
            fs::rename(from, to, ec);
            if (ec) {
                ec.clear();
                fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
                if (!ec) fs::remove(from, ec);
            }
        }
    }
};

void DeployShaders() {
    const auto dir = FilesDir() / "shaders";
    std::error_code ec;
    fs::create_directories(dir, ec);
    const auto write = [&](const char* name, const unsigned char* data, std::size_t size) {
        const auto path = dir / name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("cannot write shader " + path.string());
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        out.close();
        if (!out) throw std::runtime_error("cannot flush shader " + path.string());
    };
    write("atomic_basic.vert.spv", pal4::ohos::kAtomicBasicVertSpv, sizeof(pal4::ohos::kAtomicBasicVertSpv));
    write("atomic_basic.frag.spv", pal4::ohos::kAtomicBasicFragSpv, sizeof(pal4::ohos::kAtomicBasicFragSpv));
    write("combat_oldtv.frag.spv", pal4::ohos::kCombatOldTvFragSpv, sizeof(pal4::ohos::kCombatOldTvFragSpv));
    write("scene_blur.frag.spv", pal4::ohos::kSceneBlurFragSpv, sizeof(pal4::ohos::kSceneBlurFragSpv));
    write("scene_invert.frag.spv", pal4::ohos::kSceneInvertFragSpv, sizeof(pal4::ohos::kSceneInvertFragSpv));
    OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG,
                 "%{public}s", "runtime shaders deployed");
}

// OHOS's SDL3 OHAudio backend crashes inside
// AudioPolicyManager::RegisterAudioPolicyServerDiedCb when its renderer is
// closed and recreated in quick succession (title menu -> Bink movie -> game).
// Keep one SDL_mixer device open for the entire process lifetime instead;
// Audio/MoviePlayer/OpenAlMixerBridge all reuse this persistent mixer.
void EnsurePersistentAudioMixer() {
    static bool opened = false;
    if (opened) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        throw std::runtime_error(std::string("OHOS audio init: ") + SDL_GetError());
    if ((Mix_Init(MIX_INIT_MP3) & MIX_INIT_MP3) == 0)
        throw std::runtime_error(std::string("OHOS Mix_Init: ") + Mix_GetError());
    if (Mix_OpenAudio(48000, AUDIO_S16SYS, 2, 1024) != 0)
        throw std::runtime_error(std::string("OHOS Mix_OpenAudio: ") + Mix_GetError());
    if (Mix_AllocateChannels(32) != 32)
        throw std::runtime_error(std::string("OHOS Mix_AllocateChannels: ") + Mix_GetError());
    opened = true;
    OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG,
                 "%{public}s", "persistent SDL mixer opened");
}
} // namespace

int RunPlayerHost(int argc, char** argv, RunPlayer run) {
    HarmonyPlayerHost host;
    try {
        EnsurePersistentAudioMixer();
        DeployShaders();
        // Build a canonical argument list from the host defaults. SDL3's OHOS
        // backend owns the raw argc/argv and does not forward ArkTS options.
        std::vector<std::string> args{"pal4", "--data", host.Defaults().data.string(),
                                      "--rmlui-data", host.Defaults().ui.string(),
                                      "--logs", host.Defaults().logs.string(),
                                      "--save-root", host.Defaults().saves.string()};
        // Diagnostics: without PAL4_ARGS (which an ArkTS-launched process does not
        // inherit), accept extra launch flags from logs/pal4_args.txt, pushed over
        // hdc: e.g. "--profile-frames" to log present_count/longest_frame_ms.
        std::string extra;
        if (const char* env = std::getenv("PAL4_ARGS"); env && *env) {
            extra = env;
        } else if (std::ifstream file(host.Defaults().logs / "pal4_args.txt");
                   file && std::getline(file >> std::ws, extra)) {
            while (!extra.empty() && (extra.back() == '\r' || extra.back() == ' ')) extra.pop_back();
        }
        if (!extra.empty()) {
            std::string list(extra);
            std::size_t pos = 0;
            while (pos < list.size()) {
                while (pos < list.size() && list[pos] == ' ') ++pos;
                const auto end = list.find(' ', pos);
                if (end == std::string::npos) { args.push_back(list.substr(pos)); break; }
                args.push_back(list.substr(pos, end - pos));
                pos = end + 1;
            }
        }
        std::vector<char*> pointers;
        pointers.reserve(args.size() + 1);
        for (auto& arg : args) pointers.push_back(arg.data());
        pointers.push_back(nullptr);
        return run(static_cast<int>(args.size()), pointers.data(), host);
    } catch (const std::exception& error) {
        std::cerr << "PAL4: " << error.what() << '\n';
        OH_LOG_Print(LOG_APP, LOG_ERROR, LOG_DOMAIN, LOG_TAG,
                     "fatal: %{public}s", error.what());
        return 1;
    }
}
namespace {
// The ArkTS NAPI module libpal4input.so owns the @ohos.net.http upload bridge;
// resolve its C entry points at runtime so libmain.so has no link-time order
// dependency on the ArkTS-side CMake target.
using FeedbackPostFn = int (*)(const char*, std::size_t, char*, std::size_t);
using FeedbackDeviceIdFn = void (*)(char*, std::size_t);

void* FeedbackBridgeHandle() {
    static void* handle = []() -> void* {
        void* loaded = dlopen("libpal4input.so", RTLD_NOW | RTLD_NOLOAD);
        if (!loaded) loaded = dlopen("libpal4input.so", RTLD_NOW);
        return loaded;
    }();
    return handle;
}
}

std::string FeedbackDeviceId() {
    static FeedbackDeviceIdFn fn = []() -> FeedbackDeviceIdFn {
        void* handle = FeedbackBridgeHandle();
        return handle ? reinterpret_cast<FeedbackDeviceIdFn>(
            dlsym(handle, "pal4HarmonyFeedbackDeviceId")) : nullptr;
    }();
    if (!fn) return {};
    char buffer[160]{};
    fn(buffer, sizeof(buffer));
    return buffer;
}

FeedbackUploadResult UploadGameFeedback(std::string_view body) {
    using namespace feedback_detail;
    if (body.empty() || body.size() > kMaxBody) return {false, "Report exceeds size limit"};
    static FeedbackPostFn fn = []() -> FeedbackPostFn {
        void* handle = FeedbackBridgeHandle();
        return handle ? reinterpret_cast<FeedbackPostFn>(
            dlsym(handle, "pal4HarmonyFeedbackPost")) : nullptr;
    }();
    if (!fn) return {false, "鸿蒙反馈上传通道未就绪"};
    char response[kMaxReceipt]{};
    const int status = fn(body.data(), body.size(), response, sizeof(response));
    if (status <= 0) return {false, response[0] ? response : "鸿蒙反馈上传通道未就绪"};
    if (status != 200 && status != 201) return {false, "Report server HTTP " + std::to_string(status)};
    return Receipt(response);
}

void NotifyHarmonyFeedbackState(bool open) {
    using FeedbackStateFn = void (*)(int);
    static bool last = false;
    if (last == open) return;
    last = open;
    static FeedbackStateFn fn = []() -> FeedbackStateFn {
        void* handle = FeedbackBridgeHandle();
        return handle ? reinterpret_cast<FeedbackStateFn>(
            dlsym(handle, "pal4HarmonyFeedbackState")) : nullptr;
    }();
    if (fn) fn(open ? 1 : 0);
}

void NotifyHarmonyUiState(int mask) {
    using UiStateFn = void (*)(int);
    static int last = -1;
    if (last == mask) return;
    last = mask;
    static UiStateFn fn = []() -> UiStateFn {
        void* handle = FeedbackBridgeHandle();
        return handle ? reinterpret_cast<UiStateFn>(
            dlsym(handle, "pal4HarmonyUiState")) : nullptr;
    }();
    if (fn) fn(mask);
}

bool StoryAutoAdvanceEnabled() noexcept {
    using EnabledFn = int (*)();
    static EnabledFn fn = []() -> EnabledFn {
        void* handle = FeedbackBridgeHandle();
        return handle ? reinterpret_cast<EnabledFn>(
            dlsym(handle, "pal4HarmonyStoryAutoAdvanceEnabled")) : nullptr;
    }();
    return fn && fn() != 0;
}

bool ConsumeHarmonyMovieSkip() noexcept {
    // [PAL4_OHOS 加固] 不缓存解析结果：首次导入后 libpal4input.so 可能晚于
    // libmain.so 加载，若缓存了空函数指针会导致之后所有跳过请求永久失效。
    using SkipFn = int (*)();
    void* handle = FeedbackBridgeHandle();
    if (!handle) return false;
    auto fn = reinterpret_cast<SkipFn>(dlsym(handle, "pal4HarmonyConsumeMovieSkip"));
    return fn && fn() != 0;
}

bool StoryAutoSpeedEnabled() noexcept {
    // [PAL4_OHOS 路线] 鸿蒙端对话加速由顶部「对话加速」按钮与物理 F10 独立控制，
    // 游戏加速由齿轮页 1/2/4/8 档控制，不再使用 Android/Apple 的自动倍速面板。
    return false;
}

unsigned HarmonyGameSpeed() noexcept {
    // [PAL4_OHOS 路线] 不缓存解析结果，避免 libpal4input.so 晚加载导致永久 1×。
    using SpeedFn = int (*)();
    void* handle = FeedbackBridgeHandle();
    if (!handle) return 1;
    auto fn = reinterpret_cast<SpeedFn>(dlsym(handle, "pal4HarmonyGameSpeed"));
    if (!fn) return 1;
    const int level = fn();
    return level == 2 || level == 4 || level == 8 ? static_cast<unsigned>(level) : 1u;
}

bool HarmonyStoryFastForward() noexcept {
    using EnabledFn = int (*)();
    void* handle = FeedbackBridgeHandle();
    if (!handle) return false;
    auto fn = reinterpret_cast<EnabledFn>(dlsym(handle, "pal4HarmonyStoryFastForward"));
    return fn && fn() != 0;
}
} // namespace pal4::sdl_game
