#pragma once
#include "core/combat/graphics_services.h"
#include "core/effects/render_texture.h"
#include <memory>
#include <filesystem>
#include <span>
#include <cstdint>
namespace pal4::portable {class RenderBackend;class ChapterCombatSystemOwner;class CombatActorManagerIdentity;}
namespace pal4::vulkan {
class Host;
class VulkanCombatScreenCatalog final : public portable::ICombatScreenCatalog {
public:
    VulkanCombatScreenCatalog(Host&,portable::RenderBackend&,portable::ChapterCombatSystemOwner&,portable::CombatActorManagerIdentity&);
    ~VulkanCombatScreenCatalog() override;
    void Initialize() override;
    void Close() override;
    void HandleScript(std::int32_t) override;
    std::size_t HandlerCount()const noexcept override;
    std::uint32_t HandlerToken(std::uint32_t)const override;
    bool Initialized()const noexcept override;
    bool HasActiveEffect()const noexcept override;
    void CompositeActiveEffect() override;
    // Capture the current main scene at a render-pass boundary. The catalog
    // and its target must remain alive until the active frame is presented.
    void SetOldTvResourceRoot(const std::filesystem::path& gameData,
        const std::filesystem::path& vertexSpv,const std::filesystem::path& fragmentSpv);
    void ConfigureOldTv(std::span<const std::uint8_t> originalFx,
        const std::filesystem::path& vertexSpv,const std::filesystem::path& fragmentSpv);
    void CaptureCurrentFrame();
    void DrawActiveEffect();
    portable::RenderTexturePixels CapturePixels()const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
