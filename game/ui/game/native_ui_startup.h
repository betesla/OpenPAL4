#pragma once
#include <filesystem>
#include <stdexcept>
#include <string_view>

namespace pal4 {
enum class NativeUiBackend { rmlui, cegui };
struct NativeUiStartup {
    NativeUiBackend backend;
    std::filesystem::path assets;
    bool asset_override{};
};

// Application composition policy, independent of widgets and game services.
// Non-player native diagnostics keep their original host unless explicitly selected.
inline NativeUiStartup SelectNativeUiStartup(bool player, bool rmlui_built,
    const std::filesystem::path& game_root, std::string_view backend = {},
    const std::filesystem::path& asset_override = {}) {
    if (!backend.empty() && backend != "rmlui" && backend != "cegui")
        throw std::invalid_argument("PAL4_UI_BACKEND must be rmlui or cegui");
    const bool modern = backend == "rmlui" ||
        (backend.empty() && (!asset_override.empty() || (player && rmlui_built)));
    if (!modern) {
        if (!asset_override.empty())
            throw std::invalid_argument("CEGUI selection conflicts with PAL4_RMLUI_DATA");
        return {NativeUiBackend::cegui, {}, false};
    }
    if (!rmlui_built)
        throw std::invalid_argument("RmlUi presentation is not built into this application");
    if (!player)
        throw std::invalid_argument("RmlUi player presentation requires --play");
    return {NativeUiBackend::rmlui,
        asset_override.empty() ? game_root / "ui" / "rmlui" : asset_override,
        !asset_override.empty()};
}

// Fail before constructing any UI engine; missing deployment never selects legacy.
inline void RequireNativeUiAssets(const NativeUiStartup& startup) {
    if (startup.backend != NativeUiBackend::rmlui) return;
    for (const auto* member : {"manifest.json", "pal4.rcss", "sprites.txt",
                              "sequences.txt", "font-metrics.txt", "layouts/MainWindow.rml"}) {
        const auto path = startup.assets / member;
        if (!std::filesystem::is_regular_file(path))
            throw std::runtime_error("RmlUi runtime asset is missing: " + path.generic_string() +
                "; deploy converted resources with deploy_runtime_assets.py");
    }
}
} // namespace pal4
