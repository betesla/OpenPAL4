#pragma once
#include "core/effects/render_device.h"
#include "core/effects/render_frame_runtime_state.h"
#include <rw.h>
#include <memory>
#include <functional>

namespace pal4::graphics {
using CameraPose=portable::RenderCamera;
using DeviceInfo=portable::RenderDeviceInfo;
enum class SampleCenters { opengl,d3d9 };

// Common librw GPU device. Context/window creation and presentation ownership
// are provided exclusively by the platform adapter. Normal retirement requires
// the original current context. After confirmed native context loss the host
// must call abandonContext before retiring owners, then create a new device.
class LibrwDevice : public portable::RenderDevice, public std::enable_shared_from_this<LibrwDevice> {
public:
    static constexpr int Width=800,Height=600;
    LibrwDevice();
    ~LibrwDevice() override;
    LibrwDevice(const LibrwDevice&) = delete;
    LibrwDevice& operator=(const LibrwDevice&) = delete;
    bool useFramebuffer(std::uint32_t framebuffer,int width,int height,std::string& error);
    std::unique_ptr<portable::RenderTexture> createRenderTexture(const portable::RenderTextureOptions&,std::string& error);
    bool setRenderTarget(portable::RenderTexture*,std::string& error) override;
    bool downsampleTexture(portable::RenderTexture&,portable::RenderTexture&,std::string& error) override;
    bool filterTexture(portable::RenderTexture&,portable::RenderTexture&,std::uint32_t iterations,std::string& error) override;
    bool renderShadowMask(portable::RenderTexture&,portable::ActorRenderer&,const CameraPose&,std::string& error) override;
    bool renderShadowProjection(portable::RenderTexture&,const portable::ShadowProjectionInput&,
        const portable::ShadowProjectionQuery&,portable::ShadowProjectionStats&,std::string& error) override;
    void shutdown();
    void abandonContext() noexcept;
    bool setCamera(const CameraPose&,std::string& error) override;
    bool classifySphere(const std::array<float,4>&,portable::SphereVisibility&,std::string& error) override;
    std::array<float,2> projectCameraScreen(const std::array<float,3>&) const override;
    bool setAmbientLight(const std::array<float,4>&,std::string& error) override;
    std::optional<std::array<float,4>> ambientLight()const override;
    portable::RenderFogRuntimeState sceneFogState()const override;
    bool setSceneFogState(const portable::RenderFogRuntimeState&,std::string& error) override;
    bool clearAmbientLight(std::string& error) override;
    bool beginFrame(const std::array<std::uint8_t,4>&,std::string& error) override;
    bool resumeAfterExternalDraw(std::string& error) override;
    bool restoreAfterExternalRenderer(std::string& error) override;
    bool captureRgba(std::vector<std::uint8_t>&,std::string& error) override;
    bool endFrame(std::string& error) override;
    bool discardCompletedFrame(std::string& error) override;
    bool present(std::string& error) override;
    const DeviceInfo& info() const override;
    bool setSampleCenters(SampleCenters,std::string& error);
    bool contextCurrent() const;
    bool contextAbandoned()const noexcept;
    bool frameActive() const;
    bool resourceChangesAllowed()const override;
    // Native objects are available only to backend factories at composition.
    rw::World* world() const;
    rw::Camera* camera() const;
    portable::RenderCameraRuntimeState CaptureCameraRuntimeState()const;
    void ValidateCameraRuntimeState(const portable::RenderCameraRuntimeState&)const;
protected:
    bool initializeEngine(rw::EngineOpenParams&,bool borrowed,std::string driver,
                          std::function<bool()> context_current,std::string& error);
public:
    // Internal library adapter: caller owns this actual auxiliary camera/frame.
    bool processShadowTexture(rw::Camera&,portable::RenderTexture&,portable::RenderTexture&,bool repeated,std::uint32_t iterations,std::string& error);
private:
    friend struct FrameRuntimeAccess;
    void ApplyCameraRuntimeState(const portable::RenderCameraRuntimeState&)noexcept;
    bool processTexture(portable::RenderTexture&,portable::RenderTexture&,bool repeated,std::uint32_t iterations,std::string& error,rw::Camera* auxiliary=nullptr);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
