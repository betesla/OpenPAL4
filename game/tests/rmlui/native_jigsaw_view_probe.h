#pragma once
#include <filesystem>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <windows.h>
#include <vector>
class asIScriptContext;
namespace pal4 {
class NativeCeguiUiSession;class NativeGameDatabase;class NativePuzzleWindow;class NativeModernGamepadUi;
class NativeScriptPuzzleRuntime;class NativeArenaLoadRuntime;
}
namespace pal4::rmlui::test {
struct NativeJigsawProbeHost {
    NativeCeguiUiSession& ui;const NativeGameDatabase& database;
    NativeArenaLoadRuntime& states;HWND window;std::uint32_t manager;
    std::filesystem::path install;
    std::function<std::unique_ptr<NativeScriptPuzzleRuntime>(asIScriptContext&)> wait;
    std::function<NativePuzzleWindow&()> layout;
    std::function<void(double)> render;
    std::function<void(std::string_view)> capture;
    std::function<std::vector<std::uint32_t>()> frozen_state;
    std::function<void()> returned,retire_inactive,stop;
    NativeModernGamepadUi& gamepad;
};
// Controlled SDK entry into production state8. The independent original DLL
// board is an oracle only; it never writes the production board or result.
class NativeJigsawViewProbe final {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    explicit NativeJigsawViewProbe(NativeJigsawProbeHost);
    ~NativeJigsawViewProbe();
    bool Observe();
};
}
