#include "sdl_player_platform.h"
#include "app/sdl/no_frame.h"
#include "binding.h"
#include "rmlui_frame_service.h"
#include "sdl_vulkan_host.h"
#include "vulkan_backend.h"
#include "vulkan_frame_capture.h"
#include "core/effects/screen_effect.h"
#include "core/base/frame_profile.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
namespace {
class VulkanFrames final:public sdl_game::FramePlatform {
    Host& host_;portable::RenderDevice& device_;SDL_Window* window_;
    std::shared_ptr<PendingFrameCapture> pendingCapture_,latestScene_,spareScene_,pendingClean_;
    // Completion owns the pending image. Discarding that frame cancels it
    // instead of poisoning subsequent RetainSceneFrame calls.
    std::weak_ptr<PendingFrameCapture> pendingScene_;
    mutable std::vector<std::uint8_t> captured_,cleanCaptured_;
    std::array<int,2> cleanSize_{},captureSize_{};
    using Clock=std::chrono::steady_clock;
    Clock::time_point nextSceneCaptureAttempt_{};
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
    Clock::time_point nextImageAttempt_{};
#endif
public:
    VulkanFrames(Host& host,portable::RenderDevice& device,SDL_Window* window):host_(host),device_(device),window_(window){}
    ~VulkanFrames()override{if(pendingCapture_||!pendingScene_.expired()||latestScene_||pendingClean_)try{host_.WaitIdle();}catch(...){}}
    int RenderWidth()const override{return 800;}
    int RenderHeight()const override{return 600;}
    void Bind()const override{if(IsFrameActive(device_))return;captured_.clear();std::string error;if(!device_.setRenderTarget(nullptr,error))throw std::runtime_error(error);}
    void BeginFrame()const override{portable::profile::Scope timing("vulkan.begin_frame");std::string error;if(!device_.beginFrame({0,0,0,255},error))throw std::runtime_error(error);}
    void Present()const override{if(!IsFrameActive(device_))return;portable::profile::Scope timing("vulkan.present");std::string error;if(!device_.endFrame(error)||!device_.present(error))throw std::runtime_error(error);}
    bool ReadyToPresent() const noexcept override { return SdlHostSurfaceReady(host_); }
    std::vector<std::uint8_t> CaptureRgba()const override{
        if(IsFrameActive(device_))return CaptureAndPresent(host_,device_,RenderWidth(),RenderHeight());
        if(captured_.empty())throw sdl_game::NoFrame{};
        // Existing replay oracles and scene consumers index a fixed logical canvas.
        const auto [w,h]=captureSize_;
        if(w==RenderWidth() && h==RenderHeight())return captured_;
        std::vector<std::uint8_t> logical(std::size_t(RenderWidth())*RenderHeight()*4);
        for(int y=0;y<RenderHeight();++y)for(int x=0;x<RenderWidth();++x){
            const auto offset=(std::size_t(y*h/RenderHeight())*w+x*w/RenderWidth())*4;
            std::copy_n(captured_.data()+offset,4,logical.data()+(y*RenderWidth()+x)*4);
        }
        return logical;
    }
    std::vector<std::uint8_t> CaptureScreenshot(int& width,int& height)const override{
        if(!IsFrameActive(device_)){
            if(captured_.empty())throw sdl_game::NoFrame{};
            width=captureSize_[0];height=captureSize_[1];
            return captured_;
        }
        const auto area=ActiveViewport(device_).extent;
        width=int(area.width);height=int(area.height);
        return CaptureAndPresent(host_,device_,width,height);
    }
    void RequestCapture()override{
        if(pendingCapture_)return;
        captured_.clear();
        const auto extent=ActiveViewport(device_).extent;
        captureSize_={int(extent.width),int(extent.height)};
        auto capture=std::make_shared<PendingFrameCapture>(host_,device_,captureSize_[0],captureSize_[1]);
        SetFrameCaptureHooks(device_,[capture]{capture->Record();},[this,capture]{
            captured_=capture->Complete();
            pendingCapture_.reset();
        });
        pendingCapture_=std::move(capture);
    }
    bool RequestCleanCapture()override{
        if(pendingClean_)return false;
        const auto area=ActiveViewport(device_).extent;
        if(!area.width || !area.height || std::uint64_t(area.width)*area.height>32000000u)return false;
        cleanCaptured_.clear();cleanSize_={int(area.width),int(area.height)};
        try {
            auto capture=std::make_shared<PendingFrameCapture>(host_,device_,cleanSize_[0],cleanSize_[1]);
            SplitFrameForSceneCapture(device_,[capture]{capture->Record(true);},[this,capture]{
                try{cleanCaptured_=capture->Complete();}
                catch(const std::exception& e){cleanCaptured_.clear();std::cerr<<"Clean capture failed: "<<e.what()<<'\n';}
                pendingClean_.reset();
            });
            pendingClean_=std::move(capture);return true;
        }catch(const std::exception& e){std::cerr<<"Clean capture unavailable: "<<e.what()<<'\n';return false;}
    }
    std::array<int,2> CleanCaptureSize() const override{return cleanSize_;}
    std::vector<std::uint8_t> CleanCaptureRgba() const override{
        if(cleanCaptured_.empty())throw sdl_game::NoFrame{};return cleanCaptured_;
    }
    bool RetainSceneFrame()override{
        if(!pendingScene_.expired())return true;
        const auto now=Clock::now();
        if(now<nextSceneCaptureAttempt_)return false;
        // The spare predates the latest scene submission. Switch waits the
        // corresponding older scene before it can submit that latest scene.
        auto capture=std::move(spareScene_);
        try{
            if(!capture || !capture->PrepareReuse(device_)){
                capture.reset(); // Free the old-size staging buffer before replacing it.
                capture=std::make_shared<PendingFrameCapture>(host_,device_,RenderWidth(),RenderHeight());
            }
        }catch(const FrameCaptureAllocationError& error){
            if(nextSceneCaptureAttempt_==Clock::time_point{})
                std::cerr<<"Scene snapshot unavailable: "<<error.what()<<'\n';
            nextSceneCaptureAttempt_=now+std::chrono::seconds(1);
            return false;
        }
        nextSceneCaptureAttempt_={};
#if defined(__SWITCH__) || defined(PAL4_TEST_GPU_SCENE_CAPTURE)
        if(!capture->SceneImageReady() && now>=nextImageAttempt_ && !capture->TryEnableSceneImage()){
            // An optional fast path must not take away the buffer fallback.
            nextImageAttempt_=now+std::chrono::seconds(1);
        }
#endif
        SplitFrameForSceneCapture(device_,[capture]{capture->Record(true);},[this,capture]{
            spareScene_=std::exchange(latestScene_,capture);
            pendingScene_.reset();
        });
        pendingScene_=capture;
        return true;
    }
    std::vector<std::uint8_t> LatestSceneRgba()const override{
        if(!latestScene_)throw std::logic_error("no presented Vulkan Scene frame available");
        return latestScene_->Complete();
    }
    void HandleEvent(const SDL_Event& event)override{HandleSdlWindowEvent(host_,window_,event);}
};
}
struct SdlPlayerPlatform::Impl {
    std::unique_ptr<Host> host;std::unique_ptr<portable::RenderBackend> backend;
    RmlVulkanHost ui;RmlUiFrameService uiFrames;VulkanFrames frames;
    Impl(SDL_Window* w,const std::filesystem::path& vertex,const std::filesystem::path& fragment,
         std::string assets,rmlui::LogTarget log,portable::UiReader reader,RenderPreferences preferences)
        :host(CreateSdlHost(w,preferences)),backend(CreateVulkanBackend(*host,vertex,fragment)),
         ui(*host,backend->device(),vertex,fragment,std::move(assets),std::move(log),std::move(reader)),uiFrames(ui),frames(*host,backend->device(),w){
        SetMainAspect4x3(backend->device(),false);
    }
};
SdlPlayerPlatform::SdlPlayerPlatform(SDL_Window* window,const std::filesystem::path& vertex,const std::filesystem::path& fragment,
    std::string assets,rmlui::LogTarget log,portable::UiReader reader,RenderPreferences preferences)
    :impl_(std::make_unique<Impl>(window,vertex,fragment,std::move(assets),std::move(log),std::move(reader),preferences)){}
SdlPlayerPlatform::~SdlPlayerPlatform()=default;
void SdlPlayerPlatform::BindChapter(portable::ChapterHost& host,bool disableShadows){BindChapterRenderer(host,*impl_->backend,*impl_->host,true,disableShadows);}
portable::RenderBackend& SdlPlayerPlatform::Backend(){return *impl_->backend;}
Host& SdlPlayerPlatform::NativeHost(){return *impl_->host;}
Rml::Context& SdlPlayerPlatform::UiContext(){return impl_->ui.Context();}
sdl_game::UiFrameService& SdlPlayerPlatform::UiFrames(){return impl_->uiFrames;}
sdl_game::FramePlatform& SdlPlayerPlatform::Frames(){return impl_->frames;}
void SdlPlayerPlatform::DrawVideoFrame(std::span<const std::uint8_t> pixels,int width,int height){impl_->ui.DrawVideoFrame(pixels,width,height);}
void SdlPlayerPlatform::DrawSceneBackground(std::span<const std::uint8_t> pixels){
    // The snapshot covers the entire output and uses the readback's logical dimensions.
    impl_->ui.DrawVideoFrame(pixels,impl_->frames.RenderWidth(),impl_->frames.RenderHeight(),false);
}
void SdlPlayerPlatform::DrawScreenFade(const portable::ScreenFadeState& fade){
    if(!fade.active || fade.alpha<=0.f)return;
    const auto alpha=static_cast<std::uint8_t>(std::clamp(std::lround(fade.alpha),0l,255l));
    const auto premultiply=[alpha](std::uint8_t color){
        return static_cast<std::uint8_t>((color*alpha+127u)/255u);
    };
    const Rml::ColourbPremultiplied color{premultiply(fade.red),premultiply(fade.green),premultiply(fade.blue),alpha};
    auto& context=UiContext();
    const auto dimensions=context.GetDimensions();
    const auto width=static_cast<float>(dimensions.x),height=static_cast<float>(dimensions.y);
    UiFrames().Draw([&]{
        auto& manager=context.GetRenderManager();
        manager.PrepareRender(dimensions);
        struct Reset {Rml::RenderManager& manager;~Reset(){manager.ResetState();}} reset{manager};
        Rml::Mesh mesh;
        mesh.vertices={{{0.f,0.f},color,{}},{{width,0.f},color,{}},
                       {{width,height},color,{}},{{0.f,height},color,{}}};
        mesh.indices={0,1,2,0,2,3};
        auto geometry=manager.MakeGeometry(std::move(mesh));
        geometry.Render({});
    });
}
}
