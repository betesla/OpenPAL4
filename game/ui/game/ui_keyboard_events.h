#pragma once

#include <cstdint>

namespace pal4 {

enum class UiKeyboardEventKind { down, up, character };

// The host supplies the source virtual-key table; the selected transport owns
// synchronous delivery. Neither this policy nor game callbacks need a UI engine.
class IUiKeyboardRuntime {
public:
    virtual ~IUiKeyboardRuntime() = default;
    virtual std::uint32_t MapVirtualKey(std::uint32_t key) = 0;
    virtual bool KeyDown(std::uint32_t scan) = 0;
    virtual bool KeyUp(std::uint32_t scan) = 0;
    virtual bool Character(std::uint32_t character) = 0;
};

class UiKeyboardEvents final {
public:
    static constexpr std::uint32_t RemapNavigationScanCode(std::uint32_t key) noexcept {
        switch (key) {
            case 17u: return 200u;
            case 30u: return 203u;
            case 31u: return 208u;
            case 32u: return 205u;
            case 57u: return 28u;
            default: return key;
        }
    }

    static bool Process(UiKeyboardEventKind kind, std::uint32_t value,
                        IUiKeyboardRuntime& runtime) {
        if (kind == UiKeyboardEventKind::character) return runtime.Character(value);
        const auto key = runtime.MapVirtualKey(value);
        if (kind == UiKeyboardEventKind::down) {
            // Original Escape activation occurs on release, including its down.
            if (key == 1u) return false;
            return runtime.KeyDown(RemapNavigationScanCode(key));
        }
        if (key == 1u) static_cast<void>(runtime.KeyDown(key));
        return runtime.KeyUp(RemapNavigationScanCode(key));
    }
};

}  // namespace pal4
