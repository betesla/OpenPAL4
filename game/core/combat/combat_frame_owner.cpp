#include "core/combat/combat_frame_owner.h"

#include <cmath>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::portable {

CombatRenderFrameOwner::CombatRenderFrameOwner(
    RenderBackend& backend, CombatCameraProvider& camera,
    pal4::ICombatSystemFrameRenderer& renderer, PrepareCamera prepare_camera,
    ActiveWorld active_world, Elapsed elapsed, Readback readback,
    std::array<std::uint8_t, 4> clear)
    : backend_(backend), camera_(camera), renderer_(renderer),
      prepare_camera_(std::move(prepare_camera)),
      active_world_(std::move(active_world)), elapsed_(std::move(elapsed)),
      readback_(std::move(readback)), clear_(clear) {
    if (!prepare_camera_)
        throw std::invalid_argument("Combat frame owner requires a camera preparation owner");
    if (!active_world_)
        throw std::invalid_argument("Combat frame owner requires a world lease resolver");
    if (!elapsed_)
        throw std::invalid_argument("Combat frame owner requires the active frame delta owner");
}

void CombatRenderFrameOwner::SetReadback(Readback readback) {
    if (rendering_)
        throw std::logic_error("Combat readback callback cannot change during a frame");
    readback_ = std::move(readback);
}

void CombatRenderFrameOwner::SetComposite(std::function<void()> composite) {
    if(rendering_)throw std::logic_error("Combat composition cannot change during a frame");
    composite_=std::move(composite);
}

void CombatRenderFrameOwner::Render(std::uint32_t frame) {
    if (rendering_)
        throw std::logic_error("Combat outer frame cannot reenter");
    if (!frame)
        throw std::invalid_argument("Combat outer frame token is zero");
    rendering_ = true;
    struct Reset final {
        bool& value;
        ~Reset() { value = false; }
    } reset{rendering_};

    const Scene* world = active_world_();
    if (!world)
        throw std::logic_error("Combat frame has no active leased world");
    const float elapsed = elapsed_();
    if (!std::isfinite(elapsed) || elapsed < 0.0f)
        throw std::invalid_argument("Combat frame delta is invalid");

    auto activation = camera_.Activate();
    camera_.Update(elapsed, *world);
    prepare_camera_();

    auto& device = backend_.device();
    std::string error;
    if (!device.beginFrame(clear_, error))
        throw std::runtime_error("Combat BeginFrame failed: " + error);
    bool frame_active = true;
    try {
        renderer_.Render(frame);
        if(composite_)composite_();
        if (readback_) readback_(device);
        frame_active = false;
        if (!device.endFrame(error))
            throw std::runtime_error("Combat EndFrame failed: " + error);
    } catch (...) {
        const auto failure = std::current_exception();
        if (frame_active) {
            frame_active = false;
            std::string cleanup_error;
            const bool ended=device.endFrame(cleanup_error);
            const char* phase="EndFrame";
            bool discarded=false;
            if(ended){phase="discard";discarded=device.discardCompletedFrame(cleanup_error);}
            if(!ended || !discarded){
                std::string original="non-standard exception";
                try{std::rethrow_exception(failure);}catch(const std::exception& e){original=e.what();}catch(...){}
                throw std::runtime_error("Combat frame failed: "+original+"; "+phase+" cleanup failed: "+cleanup_error);
            }
        }
        std::rethrow_exception(failure);
    }
    static_cast<void>(activation);
}

} // namespace pal4::portable
