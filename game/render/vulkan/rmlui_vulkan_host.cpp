#include "rmlui_vulkan_host.h"
#include "core/mods/frame_controls.h"
#include "core/session/display_report.h"
#include "core/session/quality_policy.h"
#include "rmlui_vulkan_renderer.h"
#include "ui/rmlui/host/host_runtime.h"
#include <RmlUi/Core.h>
#include <stdexcept>
#include <algorithm>

namespace pal4::vulkan {
struct RmlVulkanHost::Impl {
    Host& host;std::unique_ptr<Rml::RenderInterface> renderer;pal4::rmlui::HostRuntime runtime;int logicalWidth{},logicalHeight{};
    Impl(Host& h,portable::RenderDevice& device,const std::filesystem::path& vertex,const std::filesystem::path& fragment,
         std::string assets,const std::string& log,portable::UiReader reader)
        :host(h),renderer(CreateRmlVulkanRenderer(h,device,vertex,fragment,reader)),runtime(std::move(assets),log,*renderer,std::move(reader)){}
};
RmlVulkanHost::RmlVulkanHost(Host& host,portable::RenderDevice& device,const std::filesystem::path& vertex,
    const std::filesystem::path& fragment,std::string assets,const std::string& log,portable::UiReader reader)
    :impl_(std::make_unique<Impl>(host,device,vertex,fragment,std::move(assets),log,std::move(reader))){}
RmlVulkanHost::~RmlVulkanHost()=default;
Rml::Context& RmlVulkanHost::Context(){return impl_->runtime.Context();}
void RmlVulkanHost::SetLogicalSize(int width,int height){SetRmlVulkanLogicalSize(*impl_->renderer,width,height);impl_->logicalWidth=width;impl_->logicalHeight=height;}
void RmlVulkanHost::Draw(const std::function<void()>& draw){
    if(!draw)throw std::invalid_argument("Vulkan UI draw callback missing");const auto e=impl_->host.extent();
    if(!e.width||!e.height)throw std::logic_error("Vulkan UI viewport is empty");
    Context().SetDimensions({impl_->logicalWidth?impl_->logicalWidth:static_cast<int>(e.width),impl_->logicalHeight?impl_->logicalHeight:static_cast<int>(e.height)});draw();
}
void RmlVulkanHost::DrawVideoFrame(std::span<const std::uint8_t> rgba,int width,int height,bool preserveAspect){
    const mods::controls::Submission media(true); // Movie/scene image, not a HUD batch
    if(width<=0||height<=0||rgba.size()!=std::size_t(width)*height*4)throw std::invalid_argument("invalid Vulkan video frame");
    const auto extent=impl_->host.extent();const float w=static_cast<float>(impl_->logicalWidth?impl_->logicalWidth:extent.width),h=static_cast<float>(impl_->logicalHeight?impl_->logicalHeight:extent.height);
    const auto [x,y,vw,vh]=pal4::portable::VideoBounds(w,h,width,height,preserveAspect,pal4::portable::displayReport.crop &&
        (preserveAspect||!portable::quality::active||!portable::quality::active->samples));
    const Rml::ColourbPremultiplied white{255,255,255,255};
    const Rml::Vertex vertices[]={{{x,y},white,{0,0}},{{x+vw,y},white,{1,0}},{{x+vw,y+vh},white,{1,1}},{{x,y+vh},white,{0,1}}};
    const int indices[]={0,1,2,0,2,3};auto& renderer=*impl_->renderer;
    const auto texture=renderer.GenerateTexture({rgba.data(),rgba.size()},{width,height});
    if(!texture)throw std::runtime_error("cannot allocate Vulkan video texture");
    Rml::CompiledGeometryHandle geometry{};
    try{renderer.EnableScissorRegion(false);renderer.SetTransform(nullptr);
        geometry=renderer.CompileGeometry({vertices,4},{indices,6});renderer.RenderGeometry(geometry,{0,0},texture);}
    catch(...){if(geometry)renderer.ReleaseGeometry(geometry);renderer.ReleaseTexture(texture);throw;}
    renderer.ReleaseGeometry(geometry);renderer.ReleaseTexture(texture);
}
}
