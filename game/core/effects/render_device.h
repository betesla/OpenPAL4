#pragma once
#include "core/effects/render_texture.h"
#include "core/effects/shadow_projection.h"
#include "core/effects/render_fog.h"
#include <array>
#include <bit>
#include <cstdint>
#include <string>
#include <stdexcept>
#include <vector>
#include <optional>

namespace pal4::portable {
enum class RenderProjection { perspective, parallel };
enum class SphereVisibility { outside, boundary, inside };
class ActorRenderer;
struct RenderCamera {
    std::array<float,3> eye{0,0,0},right{1,0,0},up{0,1,0},at{0,0,1};
    float nearPlane{1},farPlane{10000};
    std::array<float,2> viewWindow{1,.75f};
    RenderProjection projection{RenderProjection::perspective};
    bool operator==(const RenderCamera& b)const{
        const auto word=[](float v){return std::bit_cast<std::uint32_t>(v);};
        const auto same=[&](const auto& a,const auto& b){for(std::size_t i=0;i<a.size();++i)if(word(a[i])!=word(b[i]))return false;return true;};
        return same(eye,b.eye)&&same(right,b.right)&&same(up,b.up)&&same(at,b.at)&&same(viewWindow,b.viewWindow)&&
            word(nearPlane)==word(b.nearPlane)&&word(farPlane)==word(b.farPlane)&&projection==b.projection;
    }
};
struct RenderDeviceInfo {
    int width{800},height{600};
    std::string videoDriver,vendor,renderer,version;
    std::uint64_t framesBegun{},framesPresented{},captures{},timingSamples{};
    double cpuSubmissionMilliseconds{},gpuRenderMilliseconds{};
    bool gpuTimerAvailable{},d3d9SampleCenters{};
};
// Platform-free frame consumer. Window creation, context adoption and native
// object factories belong exclusively to the platform composition boundary.
class RenderDevice {
public:
    // Current context, no active/pending frame and no in-flight auxiliary pass.
    // Resource owners query this without importing a concrete graphics device.
    virtual bool resourceChangesAllowed()const{throw std::logic_error("render device resource lifecycle query unavailable");}
    virtual ~RenderDevice() = default;
    // Select only between completed passes (endFrame + present). nullptr
    // restores the main/borrowed composition target and its dimensions.
    virtual bool setRenderTarget(RenderTexture*,std::string& error) = 0;
    // Original auxiliary-camera passes. Require idle device and distinct,
    // same-device square surfaces; preserve camera/selected main target.
    virtual bool downsampleTexture(RenderTexture& destination,RenderTexture& source,std::string& error) = 0;
    virtual bool filterTexture(RenderTexture& first,RenderTexture& auxiliary,std::uint32_t iterations,std::string& error) = 0;
    // Shared original clear/clump/inversion pass into opaque RGB, before main
    // drawing. Caller supplies prepared shadow geometry flags and main skin pose.
    virtual bool renderShadowMask(RenderTexture&,ActorRenderer&,const RenderCamera&,std::string& error) = 0;
    // Active main frame only. Borrows an opaque mask from this device and an
    // actual synchronous world query. Does not advance cameras or game clocks.
    // Failure preserves output statistics; already drawn pixels are not undone.
    virtual bool renderShadowProjection(RenderTexture&,const ShadowProjectionInput&,
        const ShadowProjectionQuery&,ShadowProjectionStats&,std::string& error) {
        error="shadow projection is unavailable on this render device";return false;
    }
    virtual bool setCamera(const RenderCamera&,std::string& error) = 0;
    // Optional read-only diagnostics; null when no actual camera is bound.
    virtual std::optional<RenderCamera> observedCamera() const {return std::nullopt;}
    // Query the same current camera used by an active render frame. The sphere
    // is world-space (xyz,radius); failure leaves the classification unchanged.
    virtual bool classifySphere(const std::array<float,4>&,SphereVisibility&,std::string& error) = 0;
    virtual std::array<float,2> projectCameraScreen(const std::array<float,3>&) const {
        throw std::logic_error("actual camera screen projection unavailable");
    }
    virtual bool setAmbientLight(const std::array<float,4>&,std::string& error) = 0;
    virtual std::optional<std::array<float,4>> ambientLight()const {throw std::logic_error("ambient light query unavailable");}
    // Scene render-state boundary, independent of frame end/presentation.
    virtual RenderFogRuntimeState sceneFogState()const{throw std::logic_error("scene fog state unavailable");}
    virtual bool setSceneFogState(const RenderFogRuntimeState&,std::string& error){error="scene fog state unavailable";return false;}
    // Retire the device-owned ambient resource on an idle main target. Used
    // when rolling back staged resource creation; no game light is borrowed.
    virtual bool clearAmbientLight(std::string& error) {error="ambient light retirement unavailable";return false;}
    virtual bool beginFrame(const std::array<std::uint8_t,4>& clear,std::string& error) = 0;
    // Temporary composition boundary for an external renderer in the same
    // context. Restore this frame's target/camera/state without clearing color
    // or depth, advancing clocks, presenting, or starting a second frame.
    virtual bool resumeAfterExternalDraw(std::string& error) = 0;
    // A foreign renderer may also initialize or retire while no frame is
    // active (for example, a movie before the first arena). Invalidate/restore
    // cached device state without clearing pixels or advancing frame counters.
    virtual bool restoreAfterExternalRenderer(std::string& error) {
        error="external renderer state restoration is unavailable";return false;
    }
    virtual bool captureRgba(std::vector<std::uint8_t>& topDownRgba,std::string& error) = 0;
    virtual bool endFrame(std::string& error) = 0;
    // Retire an ended frame without presenting its potentially partial image.
    virtual bool discardCompletedFrame(std::string& error) {error="completed frame discard unavailable";return false;}
    virtual bool present(std::string& error) = 0;
    virtual const RenderDeviceInfo& info() const = 0;
};
}
