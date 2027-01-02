// ArkTS -> SDL3 input bridge for HarmonyOS.
// XComponent touch events are not turned into SDL mouse button events by the
// OHOS backend, so forward them through NAPI + SDL_PushEvent. sdl2-compat
// translates these SDL3 events into the SDL2 events consumed by OpenPAL4.
#include <napi/native_api.h>
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <hilog/log.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <sys/time.h>

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0xD004200
#define LOG_TAG "PAL4/Input"

namespace {
void LogInfo(const char* fmt, ...) {
    char buffer[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG, "%{public}s", buffer);
}

// [PAL4_OHOS 诊断] 沙盒输入日志：与 hilog 并行记录带毫秒时间戳的输入事件，
// 由 ArkTS 通过 setLogFile 指定沙盒路径，用户可在「诊断」面板一键导出。
// 文件写入带线程锁，窗口 ESC 过滤器与 NAPI 主线程共用同一时间线。
std::mutex g_logMutex;
std::string g_logPath;
constexpr std::uint64_t kMaxInputLogBytes = 4 * 1024 * 1024;

void LogEvent(const char* fmt, ...) {
    char body[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(body, sizeof(body), fmt, args);
    va_end(args);
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_logPath.empty()) return;
    struct timeval tv{};
    gettimeofday(&tv, nullptr);
    const long localSec = tv.tv_sec + 8 * 3600; // UTC+8 与设备状态栏一致
    char stamp[64];
    snprintf(stamp, sizeof(stamp), "%02ld:%02ld:%02ld.%03ld",
             (localSec / 3600) % 24, (localSec / 60) % 60, localSec % 60,
             tv.tv_usec / 1000);
    FILE* fp = fopen(g_logPath.c_str(), "a");
    if (!fp) return;
    if (fseek(fp, 0, SEEK_END) == 0 && ftell(fp) > static_cast<long>(kMaxInputLogBytes)) {
        fclose(fp);
        fp = fopen(g_logPath.c_str(), "w");
        if (fp) fprintf(fp, "%s [log rotated]\n", stamp);
    }
    if (fp) {
        fprintf(fp, "%s %s\n", stamp, body);
        fclose(fp);
    }
}

// libSDL3.so is loaded by the OHOS XComponent backend, possibly with RTLD_LOCAL.
// Resolve its symbols at runtime instead of adding a link-time dependency.
struct Sdl3Api {
    bool (*PushEvent)(SDL_Event*);
    SDL_Window** (*GetWindows)(int*);
    bool (*GetWindowSize)(SDL_Window*, int*, int*);
    void (*Free)(void*);
    SDL_Scancode (*GetScancodeFromKey)(SDL_Keycode, SDL_Keymod*);
    const bool* (*GetKeyboardState)(int*);
};

const Sdl3Api* Api() {
    static Sdl3Api api{};
    static bool resolved = false;
    if (resolved) return &api;
    void* handle = dlopen("libSDL3.so", RTLD_NOW | RTLD_NOLOAD);
    if (!handle) handle = dlopen("libSDL3.so", RTLD_NOW);
    if (!handle) {
        LogInfo("libSDL3.so unavailable: %s", dlerror());
        return nullptr;
    }
    api.PushEvent = reinterpret_cast<decltype(api.PushEvent)>(dlsym(handle, "SDL_PushEvent"));
    api.GetWindows = reinterpret_cast<decltype(api.GetWindows)>(dlsym(handle, "SDL_GetWindows"));
    api.GetWindowSize = reinterpret_cast<decltype(api.GetWindowSize)>(dlsym(handle, "SDL_GetWindowSize"));
    api.Free = reinterpret_cast<decltype(api.Free)>(dlsym(handle, "SDL_free"));
    api.GetScancodeFromKey = reinterpret_cast<decltype(api.GetScancodeFromKey)>(
        dlsym(handle, "SDL_GetScancodeFromKey"));
    api.GetKeyboardState = reinterpret_cast<decltype(api.GetKeyboardState)>(
        dlsym(handle, "SDL_GetKeyboardState"));
    resolved = api.PushEvent && api.GetWindows && api.GetWindowSize && api.Free &&
               api.GetScancodeFromKey && api.GetKeyboardState;
    LogInfo("SDL3 api push=%d windows=%d size=%d free=%d scan=%d keys=%d",
            api.PushEvent ? 1 : 0, api.GetWindows ? 1 : 0, api.GetWindowSize ? 1 : 0,
            api.Free ? 1 : 0, api.GetScancodeFromKey ? 1 : 0, api.GetKeyboardState ? 1 : 0);
    LogEvent("INIT sdl3_api resolved=%d push=%d keys=%d",
             resolved ? 1 : 0, api.PushEvent ? 1 : 0, api.GetKeyboardState ? 1 : 0);
    return resolved ? &api : nullptr;
}

// Window-level ESC filter (pattern from F:/war3/publish/war3/ohos/EscapeFilter.cpp).
// On 2in1/PC HarmonyOS treats physical ESC as a system back/minimise shortcut; an
// ArkUI onKeyEvent cannot stop it. A native key-event filter swallows ESC before
// the window manager sees it and queues only press/release edges for ArkTS to
// forward into SDL.
constexpr int32_t kOhKeyEscape = 2070;
constexpr int32_t kOhKeyActionDown = 1;
constexpr int32_t kOhKeyActionUp = 2;

struct WindowManagerApi {
    int32_t (*RegisterKeyEventFilter)(int32_t, bool (*)(void*));
    int32_t (*UnregisterKeyEventFilter)(int32_t);
    int32_t (*GetKeyEventKeyCode)(const void*);
    int32_t (*GetKeyEventAction)(const void*);
};

const WindowManagerApi* WindowApi() {
    static WindowManagerApi api{};
    static bool resolved = false;
    if (resolved) return &api;
    void* handle = dlopen("libnative_window_manager.so", RTLD_LAZY);
    if (!handle) {
        LogInfo("libnative_window_manager.so unavailable: %s", dlerror());
        return nullptr;
    }
    api.RegisterKeyEventFilter = reinterpret_cast<decltype(api.RegisterKeyEventFilter)>(
        dlsym(handle, "OH_NativeWindowManager_RegisterKeyEventFilter"));
    api.UnregisterKeyEventFilter = reinterpret_cast<decltype(api.UnregisterKeyEventFilter)>(
        dlsym(handle, "OH_NativeWindowManager_UnregisterKeyEventFilter"));
    api.GetKeyEventKeyCode = reinterpret_cast<decltype(api.GetKeyEventKeyCode)>(
        dlsym(handle, "OH_Input_GetKeyEventKeyCode"));
    api.GetKeyEventAction = reinterpret_cast<decltype(api.GetKeyEventAction)>(
        dlsym(handle, "OH_Input_GetKeyEventAction"));
    resolved = api.RegisterKeyEventFilter && api.UnregisterKeyEventFilter &&
               api.GetKeyEventKeyCode && api.GetKeyEventAction;
    LogInfo("window manager api register=%d unregister=%d keycode=%d action=%d",
            api.RegisterKeyEventFilter ? 1 : 0, api.UnregisterKeyEventFilter ? 1 : 0,
            api.GetKeyEventKeyCode ? 1 : 0, api.GetKeyEventAction ? 1 : 0);
    LogEvent("INIT window_api resolved=%d register=%d",
             resolved ? 1 : 0, api.RegisterKeyEventFilter ? 1 : 0);
    return resolved ? &api : nullptr;
}

constexpr std::size_t kEscQueueCapacity = 64;
std::atomic<unsigned char> g_escQueue[kEscQueueCapacity]; // 1 = down, 0 = up
std::atomic<std::size_t> g_escHead{0};
std::atomic<std::size_t> g_escTail{0};
std::atomic<bool> g_escDown{false};
// [PAL4_OHOS 路线] 播片跳过按钮的原生原子请求：绕过 SDL3 事件队列与 sdl2-compat
// 转换，首启冷编译阻塞主线程期间点击也不会丢事件，主循环恢复后立即消费。
std::atomic<bool> g_movieSkipRequested{false};
// [PAL4_OHOS 路线] 首启冷编译/冷磁盘 I/O 可能阻塞 ArkTS 主线程，使 ArkUI 侧的
// ESC 抬起边沿迟到或丢失。记录按下时刻，超时后允许下一次按下重新进入，避免
// g_escDown 永久锁死导致播片无法跳过（重启才恢复）。
std::chrono::steady_clock::time_point g_escDownAt{};
std::int32_t g_escWindowId = -1;

void QueueEscEdge(bool down) {
    const std::size_t tail = g_escTail.load(std::memory_order_relaxed);
    const std::size_t next = (tail + 1) % kEscQueueCapacity;
    if (next == g_escHead.load(std::memory_order_acquire)) return;
    g_escQueue[tail].store(down ? 1 : 0, std::memory_order_relaxed);
    g_escTail.store(next, std::memory_order_release);
}

bool SyncKeyboardState(const Sdl3Api* sdl, SDL_Keycode key, bool down);

// [PAL4_OHOS 路线] 直接把 ESC 边沿推入 SDL3 事件队列，绕开 ArkTS 16ms 轮询；
// 窗口输入回调与 SDL_PushEvent 均为线程安全，主线程哪怕被首帧管线编译阻塞，
// ESC 也不会丢失。SDL3 尚未加载时退回原有的边沿队列由 ArkTS 补发。
bool DispatchEscEdge(bool down) {
    const Sdl3Api* sdl = Api();
    if (sdl) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        ev.key.key = SDLK_ESCAPE;
        ev.key.scancode = sdl->GetScancodeFromKey(SDLK_ESCAPE, nullptr);
        ev.key.down = down;
        if (sdl->PushEvent(&ev) == 1) {
            SyncKeyboardState(sdl, SDLK_ESCAPE, down);
            LogEvent("ESC dispatch down=%d via=SDL3 push=1", down ? 1 : 0);
            return true;
        }
    }
    QueueEscEdge(down);
    LogEvent("ESC dispatch down=%d via=QUEUE sdl=%d", down ? 1 : 0, sdl ? 1 : 0);
    return false;
}

bool EscKeyEventFilter(void* keyEvent) {
    const WindowManagerApi* wm = WindowApi();
    if (!wm || !keyEvent) return false;
    if (wm->GetKeyEventKeyCode(keyEvent) != kOhKeyEscape) return false;
    const int32_t action = wm->GetKeyEventAction(keyEvent);
    if (action == kOhKeyActionDown) {
        // Ignore key auto-repeat so holding ESC cannot toggle System repeatedly.
        const auto now = std::chrono::steady_clock::now();
        const bool stale = now - g_escDownAt > std::chrono::milliseconds(1500);
        const bool wasDown = g_escDown.exchange(true, std::memory_order_acq_rel);
        if (!wasDown || stale) {
            // 丢弃超时前残留的旧边沿，避免补发一次已经失效的抬起事件。
            if (stale) g_escHead.store(g_escTail.load(std::memory_order_acquire), std::memory_order_release);
            g_escDownAt = now;
            LogEvent("ESC filter DOWN accepted stale=%d wasDown=%d", stale ? 1 : 0, wasDown ? 1 : 0);
            DispatchEscEdge(true);
        } else {
            LogEvent("ESC filter DOWN ignored (repeat/locked) stale=%d", stale ? 1 : 0);
        }
    } else if (action == kOhKeyActionUp) {
        const bool wasDown = g_escDown.exchange(false, std::memory_order_acq_rel);
        LogEvent("ESC filter UP wasDown=%d", wasDown ? 1 : 0);
        if (wasDown) DispatchEscEdge(false);
    } else {
        LogEvent("ESC filter OTHER action=%d", action);
        return false;
    }
    return true; // swallow: window manager must not minimise on ESC
}

double ReadNumber(napi_env env, napi_value value, double fallback) {
    napi_valuetype type = napi_undefined;
    if (napi_typeof(env, value, &type) != napi_ok || type != napi_number) return fallback;
    double result = fallback;
    return napi_get_value_double(env, value, &result) == napi_ok ? result : fallback;
}

int32_t ReadInt(napi_env env, napi_value value, int32_t fallback) {
    napi_valuetype type = napi_undefined;
    if (napi_typeof(env, value, &type) != napi_ok || type != napi_number) return fallback;
    int32_t result = fallback;
    return napi_get_value_int32(env, value, &result) == napi_ok ? result : fallback;
}

std::atomic<int> g_lastMouseX{0};
std::atomic<int> g_lastMouseY{0};
constexpr Uint32 kRightDragCode = 2;
std::atomic<bool> g_rightMouseDown{false};

// injectMouse(x: number, y: number, button: number, state: number): boolean
// x/y are physical pixels relative to the XComponent (ArkTS vp2px).
// state: 1 = button down, 0 = button up, -1 = motion only.
napi_value InjectMouse(napi_env env, napi_callback_info info) {
    size_t argc = 4;
    napi_value argv[4] = {nullptr, nullptr, nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 4) {
        return nullptr;
    }
    const double x = ReadNumber(env, argv[0], 0.0);
    const double y = ReadNumber(env, argv[1], 0.0);
    const int32_t button = ReadInt(env, argv[2], 1);
    const int32_t state = ReadInt(env, argv[3], -1);
    g_lastMouseX.store(static_cast<int>(x));
    g_lastMouseY.store(static_cast<int>(y));

    const Sdl3Api* sdl = Api();
    int winW = 0, winH = 0;
    if (sdl) {
        int count = 0;
        SDL_Window** windows = sdl->GetWindows(&count);
        if (windows && count > 0 && windows[0]) {
            sdl->GetWindowSize(windows[0], &winW, &winH);
        }
        if (windows) sdl->Free(windows);
    }

    bool ok = false;
    if (sdl) {
        SDL_Event motion{};
        motion.type = SDL_EVENT_MOUSE_MOTION;
        motion.motion.x = static_cast<float>(x);
        motion.motion.y = static_cast<float>(y);
        sdl->PushEvent(&motion);

        ok = true;
        if (state >= 0) {
            SDL_Event ev{};
            ev.type = state == 1 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            ev.button.button = static_cast<Uint8>(button);
            ev.button.down = state == 1;
            ev.button.clicks = 1;
            ev.button.x = static_cast<float>(x);
            ev.button.y = static_cast<float>(y);
            ok = sdl->PushEvent(&ev) == 1;
        }
    }
    // Touch motion can fire >120 Hz; logging every move adds avoidable main-thread
    // hilog overhead. Keep only button transitions for diagnostics.
    if (state >= 0) {
        LogInfo("injectMouse x=%d y=%d btn=%d state=%d win=%dx%d push=%d",
                static_cast<int>(x), static_cast<int>(y), button, state,
                winW, winH, ok ? 1 : 0);
        LogEvent("MOUSE btn=%d state=%d x=%d y=%d push=%d",
                 button, state, static_cast<int>(x), static_cast<int>(y), ok ? 1 : 0);
    }
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// Right/middle mouse buttons and wheel are needed on 2in1 devices: OpenPAL4
// rotates the free camera only while SDL_BUTTON_RIGHT is held and motion.state
// has SDL_BUTTON_RMASK. Touch injection only ever sends button 1, so expose
// explicit button/motion/wheel injection for ArkTS onMouse.
napi_value InjectMouseButton(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value argv[2] = {nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 2) {
        return nullptr;
    }
    const int32_t button = ReadInt(env, argv[0], 3);
    bool down = false;
    napi_get_value_bool(env, argv[1], &down);
    if (button == SDL_BUTTON_RIGHT) g_rightMouseDown.store(down);
    const Sdl3Api* sdl = Api();
    bool ok = false;
    if (sdl) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.button = static_cast<Uint8>(button);
        ev.button.down = down;
        ev.button.clicks = 1;
        ev.button.x = static_cast<float>(g_lastMouseX.load());
        ev.button.y = static_cast<float>(g_lastMouseY.load());
        ok = sdl->PushEvent(&ev) == 1;
    }
    LogInfo("injectMouseButton btn=%d down=%d push=%d", button, down ? 1 : 0, ok ? 1 : 0);
    LogEvent("MOUSE_BUTTON btn=%d down=%d push=%d", button, down ? 1 : 0, ok ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// injectMouseMove(x, y, buttonMask, relX, relY): motion with explicit button mask
// so right-drag camera orbit is recognised by sdl2-compat -> OpenPAL4.
napi_value InjectMouseMove(napi_env env, napi_callback_info info) {
    size_t argc = 5;
    napi_value argv[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 5) {
        return nullptr;
    }
    const double x = ReadNumber(env, argv[0], 0.0);
    const double y = ReadNumber(env, argv[1], 0.0);
    const int32_t mask = ReadInt(env, argv[2], 0);
    const double relX = ReadNumber(env, argv[3], 0.0);
    const double relY = ReadNumber(env, argv[4], 0.0);
    const Sdl3Api* sdl = Api();
    bool ok = false;
    if (sdl) {
        SDL_Event ev{};
        ev.type = SDL_EVENT_MOUSE_MOTION;
        ev.motion.x = static_cast<float>(x);
        ev.motion.y = static_cast<float>(y);
        ev.motion.xrel = static_cast<float>(relX);
        ev.motion.yrel = static_cast<float>(relY);
        ev.motion.state = static_cast<Uint32>(mask);
        ok = sdl->PushEvent(&ev) == 1;
        // sdl2-compat does not preserve SDL3 motion.state reliably, so also
        // forward right-drag deltas through the same SDL_USEREVENT channel used
        // by the OHOS camera stick (code=2 -> cameraMouseX/Y in main.cpp).
        if (g_rightMouseDown.load() && (relX != 0.0 || relY != 0.0)) {
            SDL_Event drag{};
            drag.type = SDL_EVENT_USER;
            drag.user.code = kRightDragCode;
            drag.user.data1 = reinterpret_cast<void*>(static_cast<std::intptr_t>(std::llround(relX)));
            drag.user.data2 = reinterpret_cast<void*>(static_cast<std::intptr_t>(std::llround(relY)));
            (void)sdl->PushEvent(&drag);
        }
    }
    LogInfo("injectMouseMove x=%d y=%d mask=%d rel=%d,%d right=%d",
            static_cast<int>(x), static_cast<int>(y), mask,
            static_cast<int>(relX), static_cast<int>(relY), g_rightMouseDown.load() ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// injectMouseWheel(delta): wheel steps for camera zoom.
napi_value InjectMouseWheel(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    const int32_t delta = ReadInt(env, argv[0], 0);
    const Sdl3Api* sdl = Api();
    bool ok = false;
    if (sdl) {
        SDL_Event ev{};
        ev.type = SDL_EVENT_MOUSE_WHEEL;
        ev.wheel.y = static_cast<float>(delta);
        ev.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        ok = sdl->PushEvent(&ev) == 1;
    }
    LogInfo("injectMouseWheel delta=%d push=%d", delta, ok ? 1 : 0);
    LogEvent("WHEEL delta=%d push=%d", delta, ok ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// SDL_PushEvent only queues an event; OpenPAL4's scene movement reads
// SDL_GetKeyboardState() directly (through sdl2-compat, which returns SDL3's
// internal bool[512] array). Keep that array in sync so virtual keys can move
// the character, not just trigger menu key events.
bool SyncKeyboardState(const Sdl3Api* sdl, SDL_Keycode key, bool down) {
    const SDL_Scancode scancode = sdl->GetScancodeFromKey(key, nullptr);
    if (scancode == SDL_SCANCODE_UNKNOWN || static_cast<int>(scancode) >= 512) return false;
    auto* state = const_cast<bool*>(sdl->GetKeyboardState(nullptr));
    if (!state) return false;
    state[static_cast<int>(scancode)] = down;
    return true;
}

// injectKey(keycode: number, down: boolean): boolean
napi_value InjectKey(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value argv[2] = {nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 2) {
        return nullptr;
    }
    const int32_t key = ReadInt(env, argv[0], 0);
    bool down = false;
    napi_get_value_bool(env, argv[1], &down);

    const Sdl3Api* sdl = Api();
    bool ok = false;
    if (sdl) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        ev.key.key = static_cast<SDL_Keycode>(key);
        ev.key.scancode = sdl->GetScancodeFromKey(ev.key.key, nullptr);
        ev.key.down = down;
        ok = sdl->PushEvent(&ev) == 1;
        SyncKeyboardState(sdl, ev.key.key, down);
    }
    LogInfo("injectKey key=%d down=%d push=%d", key, down ? 1 : 0, ok ? 1 : 0);
    LogEvent("KEY key=%d down=%d push=%d", key, down ? 1 : 0, ok ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// holdKey(keycode: number, down: boolean): boolean
// Re-assert a held virtual key in SDL3's keyboard state without queuing
// another KEYDOWN event (avoids menu key repeat while keeping movement held).
napi_value HoldKey(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value argv[2] = {nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 2) {
        return nullptr;
    }
    const int32_t key = ReadInt(env, argv[0], 0);
    bool down = false;
    napi_get_value_bool(env, argv[1], &down);

    const Sdl3Api* sdl = Api();
    const bool ok = sdl && SyncKeyboardState(sdl, static_cast<SDL_Keycode>(key), down);
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// injectCamera(x: number, y: number): boolean
// Continuous free-look stick. x/y are normalized [-1, 1] analog offsets from
// the circular camera pad; libmain consumes SDL_USEREVENT(code=1) and turns
// them into GameCamera::Orbit yaw/pitch deltas. Identical consecutive values
// are deduplicated to avoid flooding the SDL event queue during touch moves.
constexpr Uint32 kCameraStickCode = 1;
napi_value InjectCamera(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value argv[2] = {nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 2) {
        return nullptr;
    }
    const double nx = std::min(1.0, std::max(-1.0, ReadNumber(env, argv[0], 0.0)));
    const double ny = std::min(1.0, std::max(-1.0, ReadNumber(env, argv[1], 0.0)));
    const auto ix = static_cast<std::intptr_t>(nx * 1000.0);
    const auto iy = static_cast<std::intptr_t>(ny * 1000.0);

    static std::intptr_t lastX = 0, lastY = 0;
    bool ok = true;
    if (ix != lastX || iy != lastY) {
        lastX = ix;
        lastY = iy;
        const Sdl3Api* sdl = Api();
        if (sdl) {
            SDL_Event ev{};
            ev.type = SDL_EVENT_USER;
            ev.user.code = kCameraStickCode;
            ev.user.data1 = reinterpret_cast<void*>(ix);
            ev.user.data2 = reinterpret_cast<void*>(iy);
            ok = sdl->PushEvent(&ev) == 1;
        } else {
            ok = false;
        }
    }
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// injectText(text: string): boolean
// Feeds text into SDL's text-input queue so the in-game feedback form can be
// filled without a physical keyboard. SDL3 does not copy SDL_TextInputEvent.text
// on PushEvent, so keep recent chunks alive until SDL2-compat consumes them.
std::deque<std::string> g_textChunks;
napi_value InjectText(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    size_t len = 0;
    if (napi_get_value_string_utf8(env, argv[0], nullptr, 0, &len) != napi_ok) len = 0;
    std::string utf8(len, '\0');
    if (len > 0) {
        size_t copied = 0;
        napi_get_value_string_utf8(env, argv[0], &utf8[0], utf8.size() + 1, &copied);
        utf8.resize(copied);
    }
    const Sdl3Api* sdl = Api();
    bool ok = sdl && !utf8.empty();
    constexpr std::size_t kChunkLimit = 31; // SDL2 text.text is char[32]
    if (ok) {
        for (std::size_t pos = 0; pos < utf8.size();) {
            std::size_t end = pos;
            while (end < utf8.size() && end - pos < kChunkLimit) {
                const auto c = static_cast<unsigned char>(utf8[end]);
                const std::size_t step = (c & 0x80) == 0 ? 1
                                       : (c & 0xE0) == 0xC0 ? 2
                                       : (c & 0xF0) == 0xE0 ? 3 : 4;
                if (end + step > utf8.size() || end + step - pos > kChunkLimit) break;
                end += step;
            }
            if (end == pos) ++end; // malformed UTF-8 fallback
            g_textChunks.emplace_back(utf8.substr(pos, end - pos));
            if (g_textChunks.size() > 64) g_textChunks.pop_front();
            SDL_Event ev{};
            ev.type = SDL_EVENT_TEXT_INPUT;
            ev.text.text = g_textChunks.back().c_str();
            ok = sdl->PushEvent(&ev) == 1 && ok;
            pos = end;
        }
    }
    LogInfo("injectText chars=%zu push=%d", utf8.size(), ok ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// Feedback upload bridge. GameFeedback::Submit calls UploadGameFeedback on a
// std::async worker thread; NAPI may only touch a JS environment on the JS
// thread, so the request is handed over via a thread-safe function and the
// worker waits for ArkTS @ohos.net.http to call feedbackUploadResult().
napi_threadsafe_function g_feedbackUploader = nullptr;
std::mutex g_feedbackMutex;
std::condition_variable g_feedbackCv;
bool g_feedbackWaiting = false;
bool g_feedbackDone = false;
int g_feedbackStatus = 0;
std::string g_feedbackResponse;
std::string g_deviceId;

void OnFeedbackDispatch(napi_env env, napi_value callback, void*, void* data) {
    std::unique_ptr<std::string> body(static_cast<std::string*>(data));
    if (!callback || !body) return;
    napi_value global = nullptr, arg = nullptr, result = nullptr;
    if (napi_get_global(env, &global) != napi_ok ||
        napi_create_string_utf8(env, body->c_str(), body->size(), &arg) != napi_ok) {
        return;
    }
    if (napi_call_function(env, global, callback, 1, &arg, &result) != napi_ok) {
        napi_value ignored = nullptr;
        if (napi_get_and_clear_last_exception(env, &ignored) != napi_ok) {
            // no pending exception
        }
    }
}

// setFeedbackUploader(fn: (body: string) => void): boolean
napi_value SetFeedbackUploader(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    napi_valuetype type = napi_undefined;
    const bool valid = napi_typeof(env, argv[0], &type) == napi_ok && type == napi_function;
    if (valid) {
        napi_value name = nullptr;
        napi_create_string_utf8(env, "pal4_feedback_upload", NAPI_AUTO_LENGTH, &name);
        napi_threadsafe_function tsfn = nullptr;
        if (napi_create_threadsafe_function(env, argv[0], nullptr, name, 0, 1, nullptr,
                                            nullptr, nullptr, OnFeedbackDispatch, &tsfn) == napi_ok) {
            g_feedbackUploader = tsfn;
            LogInfo("feedback uploader registered");
        }
    }
    napi_value out = nullptr;
    napi_get_boolean(env, valid && g_feedbackUploader != nullptr, &out);
    return out;
}

// feedbackUploadResult(status: number, response: string): void
// Called by ArkTS when the HTTP request completes (or status=0 on network error).
napi_value FeedbackUploadResult(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value argv[2] = {nullptr, nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 2) {
        return nullptr;
    }
    int32_t status = 0;
    napi_get_value_int32(env, argv[0], &status);
    size_t len = 0;
    if (napi_get_value_string_utf8(env, argv[1], nullptr, 0, &len) != napi_ok) len = 0;
    std::string response(std::min<std::size_t>(len, 4096), '\0');
    size_t copied = 0;
    if (!response.empty()) {
        napi_get_value_string_utf8(env, argv[1], &response[0], response.size() + 1, &copied);
        response.resize(copied);
    }
    {
        std::lock_guard<std::mutex> lock(g_feedbackMutex);
        if (g_feedbackWaiting) {
            g_feedbackStatus = status;
            g_feedbackResponse = std::move(response);
            g_feedbackDone = true;
            g_feedbackCv.notify_one();
        }
    }
    return nullptr;
}

// setDeviceId(id: string): void -- anonymous feedback identifier from ArkTS
napi_value SetDeviceId(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    size_t len = 0;
    if (napi_get_value_string_utf8(env, argv[0], nullptr, 0, &len) == napi_ok && len <= 128) {
        std::string id(len, '\0');
        size_t copied = 0;
        napi_get_value_string_utf8(env, argv[0], &id[0], id.size() + 1, &copied);
        id.resize(copied);
        std::lock_guard<std::mutex> lock(g_feedbackMutex);
        g_deviceId = std::move(id);
    }
    return nullptr;
}

// Feedback panel visibility listener, so ArkTS can hide virtual controls
// while the in-game feedback form is open.
napi_threadsafe_function g_feedbackStateListener = nullptr;

void OnFeedbackState(napi_env env, napi_value callback, void*, void* data) {
    if (!callback) return;
    napi_value global = nullptr, arg = nullptr, result = nullptr;
    if (napi_get_global(env, &global) != napi_ok) return;
    napi_get_boolean(env, data != nullptr, &arg);
    if (napi_call_function(env, global, callback, 1, &arg, &result) != napi_ok) {
        napi_value ignored = nullptr;
        (void)napi_get_and_clear_last_exception(env, &ignored);
    }
}

napi_value SetFeedbackStateListener(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    napi_valuetype type = napi_undefined;
    const bool valid = napi_typeof(env, argv[0], &type) == napi_ok && type == napi_function;
    if (valid) {
        napi_value name = nullptr;
        napi_create_string_utf8(env, "pal4_feedback_state", NAPI_AUTO_LENGTH, &name);
        napi_threadsafe_function tsfn = nullptr;
        if (napi_create_threadsafe_function(env, argv[0], nullptr, name, 0, 1, nullptr,
                                            nullptr, nullptr, OnFeedbackState, &tsfn) == napi_ok) {
            g_feedbackStateListener = tsfn;
        }
    }
    napi_value out = nullptr;
    napi_get_boolean(env, valid && g_feedbackStateListener != nullptr, &out);
    return out;
}

// Single atomic UI-state bitmask listener (1=menu, 2=movie, 4=combat,
// 8=dialogue, 16=story fast-forward, 32=game speed > 1). One TSFN avoids
// interleaved callbacks that caused field pads to flicker during dialogue.
napi_threadsafe_function g_uiStateListener = nullptr;
std::atomic<bool> g_storyAutoAdvance{false};
// [PAL4_OHOS 路线] 对话加速与游戏加速分离的原生原子状态。
std::atomic<bool> g_storyFastForward{false};
std::atomic<int> g_gameSpeed{1};

void OnUiState(napi_env env, napi_value callback, void*, void* data) {
    if (!callback) return;
    napi_value global = nullptr, arg = nullptr, result = nullptr;
    if (napi_get_global(env, &global) != napi_ok) return;
    if (napi_create_int32(env, static_cast<int32_t>(reinterpret_cast<std::intptr_t>(data)),
                          &arg) != napi_ok) return;
    if (napi_call_function(env, global, callback, 1, &arg, &result) != napi_ok) {
        napi_value ignored = nullptr;
        (void)napi_get_and_clear_last_exception(env, &ignored);
    }
}

napi_value SetUiStateListener(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    napi_valuetype type = napi_undefined;
    const bool valid = napi_typeof(env, argv[0], &type) == napi_ok && type == napi_function;
    if (valid) {
        napi_value name = nullptr;
        napi_create_string_utf8(env, "pal4_ui_state", NAPI_AUTO_LENGTH, &name);
        napi_threadsafe_function tsfn = nullptr;
        if (napi_create_threadsafe_function(env, argv[0], nullptr, name, 0, 1, nullptr,
                                            nullptr, nullptr, OnUiState, &tsfn) == napi_ok) {
            g_uiStateListener = tsfn;
        }
    }
    napi_value out = nullptr;
    napi_get_boolean(env, valid && g_uiStateListener != nullptr, &out);
    return out;
}

// setStoryAutoAdvance(enabled: boolean): boolean
napi_value SetStoryAutoAdvance(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    bool enabled = false;
    napi_get_value_bool(env, argv[0], &enabled);
    g_storyAutoAdvance.store(enabled, std::memory_order_release);
    LogInfo("setStoryAutoAdvance enabled=%d", enabled ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, true, &out);
    return out;
}

// setStoryFastForward(enabled: boolean): boolean
// [PAL4_OHOS 路线] 顶部「对话加速」开关：只加速线性剧情对话，不影响正常游戏。
napi_value SetStoryFastForward(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    bool enabled = false;
    napi_get_value_bool(env, argv[0], &enabled);
    g_storyFastForward.store(enabled, std::memory_order_release);
    LogInfo("setStoryFastForward enabled=%d", enabled ? 1 : 0);
    napi_value out = nullptr;
    napi_get_boolean(env, true, &out);
    return out;
}

// setGameSpeed(level: number): boolean
// [PAL4_OHOS 路线] 齿轮页游戏加速档位：1（不加速）/2/4/8。
napi_value SetGameSpeed(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    const int32_t level = ReadInt(env, argv[0], 1);
    const int valid = (level == 1 || level == 2 || level == 4 || level == 8) ? level : 1;
    g_gameSpeed.store(valid, std::memory_order_release);
    LogInfo("setGameSpeed level=%d", valid);
    napi_value out = nullptr;
    napi_get_boolean(env, valid == level, &out);
    return out;
}

// installEscapeFilter(windowId: number): boolean
napi_value InstallEscapeFilter(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
        return nullptr;
    }
    const int32_t windowId = ReadInt(env, argv[0], -1);
    const WindowManagerApi* wm = WindowApi();
    bool ok = false;
    if (wm && windowId >= 0) {
        if (g_escWindowId == windowId) {
            LogEvent("INIT installEscapeFilter already id=%d", windowId);
            napi_value already = nullptr;
            napi_get_boolean(env, true, &already);
            return already;
        }
        if (g_escWindowId >= 0) {
            wm->UnregisterKeyEventFilter(g_escWindowId);
        }
        ok = wm->RegisterKeyEventFilter(windowId, EscKeyEventFilter) == 0;
        if (ok) g_escWindowId = windowId;
        g_escHead.store(0, std::memory_order_release);
        g_escTail.store(0, std::memory_order_release);
        g_escDown.store(false, std::memory_order_release);
        g_escDownAt = {};
        LogInfo("installEscapeFilter id=%d ok=%d", windowId, ok ? 1 : 0);
        LogEvent("INIT installEscapeFilter id=%d ok=%d", windowId, ok ? 1 : 0);
    }
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// consumeEscapeKeys(): number[] (1 = key down, 0 = key up)
napi_value ConsumeEscapeKeys(napi_env env, napi_callback_info) {
    unsigned char events[kEscQueueCapacity]{};
    uint32_t count = 0;
    while (count < kEscQueueCapacity) {
        const std::size_t head = g_escHead.load(std::memory_order_relaxed);
        if (head == g_escTail.load(std::memory_order_acquire)) break;
        events[count++] = g_escQueue[head].load(std::memory_order_relaxed);
        g_escHead.store((head + 1) % kEscQueueCapacity, std::memory_order_release);
    }
    napi_value out = nullptr;
    if (napi_create_array_with_length(env, count, &out) != napi_ok) return nullptr;
    for (uint32_t i = 0; i < count; ++i) {
        napi_value value = nullptr;
        if (napi_create_uint32(env, events[i], &value) == napi_ok) {
            napi_set_element(env, out, i, value);
        }
    }
    return out;
}

// [PAL4_OHOS 诊断] setLogFile(path: string): boolean
// 由 ArkTS 传入沙盒文件路径，启动/清空时调用，写入一行会话头。
napi_value SetLogFile(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    bool ok = false;
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) == napi_ok && argc >= 1) {
        size_t len = 0;
        if (napi_get_value_string_utf8(env, argv[0], nullptr, 0, &len) == napi_ok && len > 0 && len <= 512) {
            std::string path(len, '\0');
            size_t copied = 0;
            if (napi_get_value_string_utf8(env, argv[0], &path[0], path.size() + 1, &copied) == napi_ok) {
                path.resize(copied);
                {
                    std::lock_guard<std::mutex> lock(g_logMutex);
                    g_logPath = path;
                    FILE* fp = fopen(path.c_str(), "w");
                    if (fp) { fprintf(fp, "=== PAL4 input log session start ===\n"); fclose(fp); ok = true; }
                }
                if (ok) LogEvent("INIT log_file_ready path=%s", path.c_str());
            }
        }
    }
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// [PAL4_OHOS 诊断] appendLog(line: string): void — ArkTS 侧写入同一时间线
napi_value AppendLog(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) == napi_ok && argc >= 1) {
        size_t len = 0;
        if (napi_get_value_string_utf8(env, argv[0], nullptr, 0, &len) == napi_ok && len > 0 && len <= 512) {
            std::string line(len, '\0');
            size_t copied = 0;
            if (napi_get_value_string_utf8(env, argv[0], &line[0], line.size() + 1, &copied) == napi_ok) {
                line.resize(copied);
                LogEvent("%s", line.c_str());
            }
        }
    }
    return nullptr;
}

// [PAL4_OHOS 诊断] clearLog(): boolean — 测试前清空，避免历史数据干扰
napi_value ClearLog(napi_env env, napi_callback_info) {
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        if (!g_logPath.empty()) {
            FILE* fp = fopen(g_logPath.c_str(), "w");
            if (fp) { fprintf(fp, "=== PAL4 input log cleared ===\n"); fclose(fp); ok = true; }
        }
    }
    napi_value out = nullptr;
    napi_get_boolean(env, ok, &out);
    return out;
}

// requestMovieSkip(): void — 由 ArkTS 播片「跳过（取消）」按钮调用。
napi_value RequestMovieSkip(napi_env env, napi_callback_info) {
    g_movieSkipRequested.store(true, std::memory_order_release);
    LogInfo("requestMovieSkip queued=1");
    napi_value out = nullptr;
    napi_get_boolean(env, true, &out);
    return out;
}

extern "C" int pal4HarmonyConsumeMovieSkip() {
    return g_movieSkipRequested.exchange(false, std::memory_order_acq_rel) ? 1 : 0;
}

napi_value Init(napi_env env, napi_value exports) {
    napi_property_descriptor desc[] = {
        {"requestMovieSkip", nullptr, RequestMovieSkip, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"installEscapeFilter", nullptr, InstallEscapeFilter, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"consumeEscapeKeys", nullptr, ConsumeEscapeKeys, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setLogFile", nullptr, SetLogFile, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"appendLog", nullptr, AppendLog, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"clearLog", nullptr, ClearLog, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectMouse", nullptr, InjectMouse, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectMouseButton", nullptr, InjectMouseButton, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectMouseMove", nullptr, InjectMouseMove, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectMouseWheel", nullptr, InjectMouseWheel, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectKey", nullptr, InjectKey, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"holdKey", nullptr, HoldKey, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectCamera", nullptr, InjectCamera, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"injectText", nullptr, InjectText, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setFeedbackUploader", nullptr, SetFeedbackUploader, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"feedbackUploadResult", nullptr, FeedbackUploadResult, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setFeedbackStateListener", nullptr, SetFeedbackStateListener, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setUiStateListener", nullptr, SetUiStateListener, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setStoryAutoAdvance", nullptr, SetStoryAutoAdvance, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setStoryFastForward", nullptr, SetStoryFastForward, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setGameSpeed", nullptr, SetGameSpeed, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setDeviceId", nullptr, SetDeviceId, nullptr, nullptr, nullptr, napi_default, nullptr},
    };
    napi_define_properties(env, exports, sizeof(desc) / sizeof(desc[0]), desc);
    return exports;
}
} // namespace

// Exported C entry points for libmain.so (resolved via dlopen/dlsym).
extern "C" int pal4HarmonyFeedbackPost(const char* body, std::size_t size,
                                       char* outResponse, std::size_t outCapacity) {
    constexpr std::size_t kMaxBody = 8 * 1024 * 1024;
    if (!body || size == 0 || size > kMaxBody) return -1;
    auto* payload = new std::string(body, size);
    napi_threadsafe_function tsfn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_feedbackMutex);
        tsfn = g_feedbackUploader;
        if (!tsfn || g_feedbackWaiting) {
            delete payload;
            return 0;
        }
        g_feedbackWaiting = true;
        g_feedbackDone = false;
        g_feedbackStatus = 0;
        g_feedbackResponse.clear();
    }
    if (napi_call_threadsafe_function(tsfn, payload, napi_tsfn_blocking) != napi_ok) {
        delete payload;
        std::lock_guard<std::mutex> lock(g_feedbackMutex);
        g_feedbackWaiting = false;
        return 0;
    }
    std::unique_lock<std::mutex> lock(g_feedbackMutex);
    const bool completed = g_feedbackCv.wait_for(lock, std::chrono::seconds(30),
                                                 [] { return g_feedbackDone; });
    if (!completed) {
        g_feedbackWaiting = false;
        if (outResponse && outCapacity) snprintf(outResponse, outCapacity, "feedback upload timeout");
        return 0;
    }
    const int status = g_feedbackStatus;
    if (outResponse && outCapacity) {
        snprintf(outResponse, outCapacity, "%s", g_feedbackResponse.c_str());
    }
    g_feedbackWaiting = false;
    g_feedbackDone = false;
    g_feedbackResponse.clear();
    return status;
}

extern "C" void pal4HarmonyFeedbackState(int open) {
    if (g_feedbackStateListener) {
        (void)napi_call_threadsafe_function(g_feedbackStateListener,
                                            reinterpret_cast<void*>(static_cast<std::intptr_t>(open)),
                                            napi_tsfn_nonblocking);
    }
}

extern "C" void pal4HarmonyUiState(int mask) {
    static std::atomic<int> lastMask{-1};
    const int prev = lastMask.exchange(mask, std::memory_order_acq_rel);
    if (prev != mask) {
        LogEvent("UI_STATE mask=%d prev=%d (menu=%d movie=%d combat=%d dialog=%d)",
                 mask, prev, (mask & 1) ? 1 : 0, (mask & 2) ? 1 : 0,
                 (mask & 4) ? 1 : 0, (mask & 8) ? 1 : 0);
    }
    if (g_uiStateListener) {
        (void)napi_call_threadsafe_function(g_uiStateListener,
                                            reinterpret_cast<void*>(static_cast<std::intptr_t>(mask)),
                                            napi_tsfn_nonblocking);
    }
}

extern "C" int pal4HarmonyStoryAutoAdvanceEnabled() {
    return g_storyAutoAdvance.load(std::memory_order_acquire) ? 1 : 0;
}

extern "C" int pal4HarmonyStoryFastForward() {
    return g_storyFastForward.load(std::memory_order_acquire) ? 1 : 0;
}

extern "C" int pal4HarmonyGameSpeed() {
    return g_gameSpeed.load(std::memory_order_acquire);
}

extern "C" void pal4HarmonyFeedbackDeviceId(char* out, std::size_t capacity) {
    if (!out || capacity == 0) return;
    std::lock_guard<std::mutex> lock(g_feedbackMutex);
    snprintf(out, capacity, "%s", g_deviceId.c_str());
}

NAPI_MODULE(pal4input, Init)
