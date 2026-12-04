#include "ui/game/native_ui_startup.h"
#include <fstream>
#include <iostream>

namespace {
void Check(bool value) { if (!value) throw std::runtime_error("UI startup contract failed"); }
template<class F> void Reject(F action) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    Check(rejected);
}
}
int main(int argc, char** argv) { try {
    Check(argc == 2);
    const auto root = std::filesystem::absolute(argv[1]);
    Check(!std::filesystem::exists(root));
    const auto normal = pal4::SelectNativeUiStartup(true, true, root);
    Check(normal.backend == pal4::NativeUiBackend::rmlui &&
          normal.assets == root / "ui/rmlui" && !normal.asset_override);
    // No resources must not mutate selection or silently bootstrap legacy.
    Reject([&] { pal4::RequireNativeUiAssets(normal); });
    Check(normal.backend == pal4::NativeUiBackend::rmlui && !std::filesystem::exists(root));
    Check(pal4::SelectNativeUiStartup(false, true, root).backend == pal4::NativeUiBackend::cegui);
    Check(pal4::SelectNativeUiStartup(true, false, root).backend == pal4::NativeUiBackend::cegui);
    const auto legacy = pal4::SelectNativeUiStartup(true, true, root, "cegui");
    Check(legacy.backend == pal4::NativeUiBackend::cegui && legacy.assets.empty());
    pal4::RequireNativeUiAssets(legacy);
    const auto override = pal4::SelectNativeUiStartup(true, true, root, {}, root / "developer-assets");
    Check(override.asset_override && override.assets == root / "developer-assets");
    Check(pal4::SelectNativeUiStartup(true, true, root, "rmlui").backend == pal4::NativeUiBackend::rmlui);
    Reject([&] { pal4::SelectNativeUiStartup(true, true, root, "unknown"); });
    Reject([&] { pal4::SelectNativeUiStartup(true, false, root, "rmlui"); });
    Reject([&] { pal4::SelectNativeUiStartup(false, true, root, "rmlui"); });
    Reject([&] { pal4::SelectNativeUiStartup(false, true, root, {}, root / "override"); });
    Reject([&] { pal4::SelectNativeUiStartup(true, true, root, "cegui", root / "override"); });
    std::cout << "Default player selection, explicit diagnostics, overrides and missing deployment pass\n";
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; } }
