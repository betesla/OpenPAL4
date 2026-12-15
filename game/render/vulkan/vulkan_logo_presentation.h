#pragma once

#include "core/session/logo_state_rules.h"
#include "ui/game/dialog_assets.h"
#include <array>
#include <filesystem>
#include <memory>

namespace pal4::portable { class RenderBackend; }

namespace pal4::vulkan {
class VulkanLogoPresentation final {
public:
    struct FrameStats {
        std::size_t particleObjects{}, visibleParticles{}, particleTriangles{};
        std::size_t animatedMaterials{}, transformedMaterials{};
        std::uint64_t particleFingerprint{14695981039346656037ull}, uvFingerprint{14695981039346656037ull};
    };
    enum class RenderLayer { all, particles, clouds };
    VulkanLogoPresentation(std::filesystem::path gameData, portable::RenderBackend&,
                           portable::UiReader);
    VulkanLogoPresentation(std::filesystem::path gameData, portable::RenderBackend&,
                           portable::UiReader, bool deferEffect);
    ~VulkanLogoPresentation();

    // Called on the idle device before the player's menu frame begins.
    void PrepareFrame();
    // Called inside that frame, before rendering the Rml menu.
    void Draw(float elapsed);
    void Advance(float elapsed);
    void Render(RenderLayer = RenderLayer::all);
    LogoEffectHandle StartEffect(const std::array<float, 3>& position);
    void SetEffectScale(const std::array<float, 3>& scale);
    void StopEffect();
    bool EffectActive() const;
    FrameStats LastFrameStats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
