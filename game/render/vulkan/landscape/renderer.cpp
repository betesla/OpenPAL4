#include "renderer.h"
#include "upload.h"
#include "pipeline.h"
#include "vulkan_render_device.h"
#include "vulkan_render_texture.h"
#include <algorithm>
#include "core/effects/render_device.h"
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace pal4::vulkan::landscape {
using Clock = std::chrono::steady_clock;
namespace {
using Surface = VulkanRenderTexture;
using Storage = Surface::Storage;
constexpr auto rgba = portable::RenderTextureFormat::rgba8;
// Spend extra samples at 1080p without multiplying native 4K render cost.
VkExtent2D shadingExtent(VkExtent2D display) {
    const float scale=std::clamp(std::min(2880.f/display.width,1620.f/display.height),1.f,1.5f);
    return {std::uint32_t(display.width*scale+.5f),std::uint32_t(display.height*scale+.5f)};
}
}
struct Renderer::State {
    Host& host;
    portable::RenderDevice& device;
    Upload upload;
    std::vector<Draw> draws;
    std::vector<View> views;
    VulkanRenderTexture sunlight,canopy,probes,reflection;
    Lighting lighting;
    std::unique_ptr<VulkanRenderTexture> cameraDepth,bed,sceneColor;
    Pipeline pipeline;
    Clock::time_point epoch = Clock::now();
    float seconds{};
    bool prepared{},clearGrade{},canopyReady{};

    State(Host& h, portable::RenderDevice& d, Package&& data)
        : host(h), device(d), upload(h,data), draws(std::move(data.draws)),
          views(std::move(data.views)),
          // Alpha is emitter orientation. An RGB view would force it to 1.
          sunlight(h,d,{4096,4096,rgba}), canopy(h,d,{1024,1024,rgba}),
          // 32 horizontal slices, two tiles per slice (radiance and moment).
          probes(h,d,{48*8*2,56*4,rgba},Storage::linear16), reflection(h,d,{1280,720,rgba},Storage::linear16),
          pipeline(h,upload,draws,
                   {sunlight.sampledView(),canopy.sampledView(),probes.sampledView(),reflection.sampledView()},
                   data.detail) {}

    void AuxiliaryPass(VulkanRenderTexture& target, Pass pass, std::array<std::uint8_t,4> clear) {
        std::string error;
        if (!device.setRenderTarget(&target,error)) throw std::runtime_error(error);
        try {
            if (!device.beginFrame(clear,error)) throw std::runtime_error(error);
            pipeline.Record(device,seconds,pass,lighting);
            if (!device.endFrame(error) || !device.present(error)) throw std::runtime_error(error);
        } catch (...) {
            if (IsFrameActive(device) && device.endFrame(error)) device.discardCompletedFrame(error);
            device.setRenderTarget(nullptr,error);
            throw;
        }
        if (!device.setRenderTarget(nullptr,error)) throw std::runtime_error(error);
    }
};

Renderer::Renderer(Host& h,portable::RenderDevice& d,const std::filesystem::path& path) {
    if (!d.resourceChangesAllowed()) throw std::logic_error("landscape: load between frames");
    state_=std::make_unique<State>(h,d,LoadPackage(path));
}
Renderer::~Renderer() {
    // The last presented frame can still reference world buffers.
    try { state_->host.WaitIdle(); } catch (...) {}
}
std::span<const View> Renderer::views() const noexcept {return state_->views;}
void Renderer::Prepare(FrameOptions options) {
    auto& s=*state_;
    if (!s.device.resourceChangesAllowed() || SelectedRenderTarget(s.device) || !s.device.observedCamera())
        throw std::logic_error("landscape: prepare on an idle main target after camera setup");
    s.prepared=false;
    const auto [x,y]=options.lighting.sunXY;
    const float xy=x*x+y*y;
    if(!std::isfinite(xy) || xy>=1.f || xy<1e-6f)
        throw std::invalid_argument("landscape: invalid horizontal sun direction");
    s.lighting=options.lighting;
    const auto extent=shadingExtent(ProjectionViewport(s.device).extent);
    if(!s.sceneColor || s.sceneColor->extent().width!=extent.width || s.sceneColor->extent().height!=extent.height){
        if(s.sceneColor)s.host.WaitIdle();
        const portable::RenderTextureOptions size{int(extent.width),int(extent.height),rgba};
        auto depth=std::make_unique<VulkanRenderTexture>(s.host,s.device,size);
        auto bed=std::make_unique<Surface>(s.host,s.device,size,Storage::linear16);
        auto scene=std::make_unique<Surface>(s.host,s.device,size,Storage::linear16);
        s.pipeline.BindSceneColor(depth->sampledView(),bed->sampledView(),scene->sampledView());
        s.cameraDepth=std::move(depth);
        s.bed=std::move(bed);
        s.sceneColor=std::move(scene);
    }
    s.clearGrade=options.clearGrade;
    // Canopy coverage is a property of this immutable world. Bake a single
    // broad sky mask at a fixed rest pose, independent of the first camera.
    if(!s.canopyReady){
        s.seconds=1.25f;
        s.AuxiliaryPass(s.canopy,Pass::canopy,{255,255,0,0});
        s.canopyReady=true;
    }
    s.seconds=options.fixedSeconds>=0.f ? options.fixedSeconds :
        std::chrono::duration<float>(Clock::now()-s.epoch).count();
    s.AuxiliaryPass(s.sunlight,Pass::sunlight,{255,255,255,255});
    s.AuxiliaryPass(s.probes,Pass::probes,{0,0,0,0});
    s.AuxiliaryPass(s.reflection,Pass::reflection,{190,208,217,255});
    s.AuxiliaryPass(*s.cameraDepth,Pass::cameraDepth,{255,255,0,0});
    // Opaque radiance and the water composite remain scene linear. The main
    // swapchain is written only once, after refraction, AA and tone mapping.
    s.AuxiliaryPass(*s.bed,Pass::color,{0,0,0,0});
    s.AuxiliaryPass(*s.sceneColor,Pass::flow,{0,0,0,0});
    s.prepared=true;
}
void Renderer::Render() {
    if (!state_->prepared || !IsFrameActive(state_->device) || IsShadowMaskPass(state_->device))
        throw std::logic_error("landscape: expected a live color pass");
    if(SelectedRenderTarget(state_->device))throw std::logic_error("landscape: main target required");
    state_->prepared=false;
    state_->pipeline.Record(state_->device,state_->seconds,Pass::resolve,state_->lighting,state_->clearGrade);
}
}
