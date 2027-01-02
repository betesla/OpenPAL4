#pragma once

#include "core/scene/minimap_scene_ui.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace pal4 {

struct MinimapFlashColor {
    float red{};
    float green{};
    float blue{};
    float alpha{};
};

class IMinimapSceneUiStatsDataRuntime {
public:
    virtual ~IMinimapSceneUiStatsDataRuntime() = default;
    [[nodiscard]] virtual std::uint32_t PlayerManager() = 0;
    [[nodiscard]] virtual std::uint32_t ReadWord(std::uint32_t address) = 0;
    [[nodiscard]] virtual std::int32_t PlayerStat(std::uint32_t state, std::uint32_t index) = 0;
    [[nodiscard]] virtual std::int32_t PlayerMaxStat(std::uint32_t state, std::uint32_t index) = 0;
    [[nodiscard]] virtual std::int32_t PlayerMode(std::uint32_t state) = 0;
};

class IMinimapSceneUiStatsRuntime : public IMinimapSceneUiStatsDataRuntime {
public:
    virtual ~IMinimapSceneUiStatsRuntime() = default;
    virtual void InitializeNameBuffer() = 0;
    [[nodiscard]] virtual std::int32_t FloatToLong(double value) = 0;
    [[nodiscard]] virtual std::string FormatName(
        std::string_view format, std::int32_t value) = 0;
    [[nodiscard]] virtual std::uint32_t GetImage(
        std::string_view imageset, std::string_view name) = 0;
    [[nodiscard]] virtual std::uint32_t CurrentImage(
        std::uint32_t window) = 0;
    virtual void SetImage(std::uint32_t window,
                          std::uint32_t image) = 0;
    [[nodiscard]] virtual bool FlashFlag() = 0;
    virtual void SetFlashFlag(bool value) = 0;
    virtual void ApplyFlashColor(std::uint32_t window,
                                 MinimapFlashColor color) = 0;
    virtual void RequestRedraw(std::uint32_t window) = 0;
    [[nodiscard]] virtual std::uint32_t CleanupNameBuffer() = 0;
};

class MinimapSceneUiStats final {
public:
    static constexpr std::string_view kImageset = "zhujiemian0";

    // 479470: the two original ten-frame masks cover the unfilled part of
    // xuecao. Despite the "mp" image prefix, stat 8 is rage, not spell MP.
    static constexpr double HpTenths(std::int32_t hp, std::int32_t maximum) {
        return maximum > 0 ? static_cast<float>(hp) / static_cast<double>(maximum) * 10.0 : 0.0;
    }
    static constexpr double RageTenths(std::int32_t rage) {
        return static_cast<double>(rage) * static_cast<double>(0.1f);
    }
    static constexpr int MaskIndex(double tenths) {
        // Truncate like CRT_Ftol, but never request an invalid sprite from
        // damaged saves or when the maximum is not yet available.
        return !(tenths > 0) ? 0 : tenths >= 9 ? 9 : static_cast<int>(tenths);
    }

    [[nodiscard]] static std::uint32_t Update(
        const MinimapSceneUiState& state,
        IMinimapSceneUiStatsRuntime& runtime);
};

}  // namespace pal4
