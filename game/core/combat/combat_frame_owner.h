#pragma once

#include "core/combat/combat_system_render.h"
#include "core/combat/combat_camera_provider.h"
#include "core/effects/render_backend.h"

#include <array>
#include <cstdint>
#include <functional>

namespace pal4::portable {

// Owns only the outer portable Combat device-frame boundary. It does not own
// presentation or any CombatSystemRender phase services.
class CombatRenderFrameOwner final : public pal4::ICombatSystemFrameRenderer {
public:
    using ActiveWorld = std::function<const Scene*()>;
    using Elapsed = std::function<float()>;
    using PrepareCamera = std::function<void()>;
    using Readback = std::function<void(RenderDevice&)>;

    CombatRenderFrameOwner(RenderBackend&, CombatCameraProvider&,
        pal4::ICombatSystemFrameRenderer&, PrepareCamera,
        ActiveWorld, Elapsed,
        Readback = {}, std::array<std::uint8_t, 4> clear = {0, 0, 0, 255});
    CombatRenderFrameOwner(const CombatRenderFrameOwner&) = delete;
    CombatRenderFrameOwner& operator=(const CombatRenderFrameOwner&) = delete;

    // The callback is sampled synchronously after draw and before EndFrame.
    // Set only between frames; the caller may restore its previous callback
    // after this owner's Render returns.
    void SetReadback(Readback);
    // Final scene/UI postprocess, before readback and EndFrame.
    void SetComposite(std::function<void()>);
    void Render(std::uint32_t frame) override;

private:
    RenderBackend& backend_;
    CombatCameraProvider& camera_;
    pal4::ICombatSystemFrameRenderer& renderer_;
    PrepareCamera prepare_camera_;
    ActiveWorld active_world_;
    Elapsed elapsed_;
    Readback readback_;
    std::function<void()> composite_;
    std::array<std::uint8_t, 4> clear_;
    bool rendering_{};
};

} // namespace pal4::portable
