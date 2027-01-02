#include "vulkan_render_device.h"
#include "rmlui_vulkan_renderer.h"
#include "core/session/quality_policy.h"
#include "core/mods/frame_controls.h"
#include "atomic_raster.h"
#include "ui/rmlui/host/texture_source.h"
#include "ui/rmlui/host/atlas_texture_cache.h"
#include "ui/rmlui/host/context_geometry.h"
#include "ui/rmlui/views/original_atlas_reader.h"
#include <RmlUi/Core.h>
#include <rw.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <unordered_set>
#include <vector>

namespace pal4::vulkan {
namespace {
class Renderer final : public Rml::RenderInterface, public pal4::rmlui::ContextGeometry {
    struct Geometry {std::vector<Rml::Vertex> vertices;std::vector<std::uint32_t> indices;};
    portable::RenderDevice& device_;AtomicRaster raster_;pal4::rmlui::OriginalAtlasReader atlases_;
    AtomicMesh scratch_;
    struct Page {rw::Texture* image{}; int width{},height{}; ~Page(){if(image)image->destroy();}};
    using TextureCache=pal4::rmlui::AtlasTextureCache<Page>;
    std::unordered_set<Geometry*> geometries_;TextureCache textures_;
    Rml::Matrix4f transform_=Rml::Matrix4f::Identity();VkRect2D clip_{};
    bool transformed_{},scissor_{},empty_{};std::uint64_t frame_{};
    int logicalWidth_{},logicalHeight_{};
    // The staging mesh owns all submitted vertices. Only the texture is
    // borrowed, and ReleaseTexture flushes it before destroying the owner.
    bool grouping_{},pendingScissor_{};
    VkRect2D pendingClip_{};
    AtomicMesh pending_;
    void ClearPending() noexcept{
        pending_.batches.clear();pending_.vertices.clear();pending_.indices.clear();
    }
    void Flush(){
        if(pending_.batches.empty())return;
        struct Reset{Renderer& self;~Reset(){self.ClearPending();}} reset{*this};
        raster_.Draw(pending_,{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},pendingScissor_?&pendingClip_:nullptr);
    }
    bool SameClip() const noexcept{
        return scissor_==pendingScissor_ && (!scissor_ ||
            (clip_.offset.x==pendingClip_.offset.x && clip_.offset.y==pendingClip_.offset.y &&
             clip_.extent.width==pendingClip_.extent.width && clip_.extent.height==pendingClip_.extent.height));
    }
public:
    Renderer(Host& host,portable::RenderDevice& device,const std::filesystem::path& v,const std::filesystem::path& f,portable::UiReader reader)
        :device_(device),raster_(host,device,v,f,true),atlases_(std::move(reader)){}
    ~Renderer() override {for(auto* g:geometries_)delete g;textures_.Clear();}
    void DrawGeometryRun(const std::function<void()>& render) override {
        Flush();
        struct Restore{bool& flag;bool prior;~Restore(){flag=prior;}} restore{grouping_,grouping_};
        grouping_=true;
        try{render();Flush();}catch(...){ClearPending();throw;}
    }
    void SetLogicalSize(int width,int height){if(width<=0||height<=0)throw std::invalid_argument("invalid Vulkan UI logical size");Flush();logicalWidth_=width;logicalHeight_=height;}
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,Rml::Span<const int> indices) override {
        if(vertices.empty()||indices.empty()||indices.size()%3||indices.size()>UINT32_MAX)throw std::invalid_argument("invalid Vulkan UI geometry");
        for(int i:indices)if(i<0||std::size_t(i)>=vertices.size())throw std::invalid_argument("invalid Vulkan UI index");
        auto geometry=std::make_unique<Geometry>();geometry->vertices.assign(vertices.begin(),vertices.end());geometry->indices.assign(indices.begin(),indices.end());
        geometries_.insert(geometry.get());return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry.release());
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle handle) override {auto* p=reinterpret_cast<Geometry*>(handle);if(geometries_.erase(p))delete p;}
    void RenderGeometry(Rml::CompiledGeometryHandle handle,Rml::Vector2f translation,Rml::TextureHandle texture) override {
        if(mods::controls::mask && !mods::controls::pass)return;
        if(scissor_ && empty_)return;auto* geometry=reinterpret_cast<Geometry*>(handle);
        if(!geometries_.contains(geometry))throw std::invalid_argument("foreign Vulkan UI geometry");
        BeginNativeUi(device_);
        TextureCache::Texture* region{};rw::Texture* image{};
        if(texture){region=textures_.Find(texture);if(!region)throw std::invalid_argument("foreign Vulkan UI texture");image=region->page->image;}
        const auto frame=device_.info().framesBegun;
        if(frame_!=frame){raster_.Begin();frame_=frame;}
        float width=float(logicalWidth_),height=float(logicalHeight_);
        if(!logicalWidth_){
            const auto area=ActiveViewport(device_);
            width=float(area.extent.width);height=float(area.extent.height);
        }
        // Bake the current transform per submission, in the same order as
        // immediate draws. Never sort, or join across different clip boxes.
        constexpr std::size_t maxVertices=4096,maxIndices=8192;
        const bool join=grouping_ && geometry->vertices.size()<=maxVertices && geometry->indices.size()<=maxIndices;
        if(!pending_.batches.empty() && (!join || pending_.batches.front().texture!=image || !SameClip() ||
           pending_.vertices.size()+geometry->vertices.size()>maxVertices ||
           pending_.indices.size()+geometry->indices.size()>maxIndices))Flush();
        AtomicMesh nested;
        auto& mesh=join?pending_:(scratch_.batches.empty()?scratch_:nested);
        if(!join){mesh.vertices.clear();mesh.vertices.reserve(geometry->vertices.size());}
        const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
        for(const auto& v:geometry->vertices){auto p=Rml::Vector4f(v.position.x+translation.x,v.position.y+translation.y,0,1);if(transformed_)p=transform_*p;
            if(!std::isfinite(p.w)||p.w<=0)throw std::runtime_error("unsupported Vulkan UI perspective clip");
            const auto& c=v.colour;const auto uv=region?region->Map(v.tex_coord):v.tex_coord;
            mesh.vertices.push_back({{2*p.x/p.w/width-1,2*p.y/p.w/height-1,0},
                {uv.x,uv.y},{c.red/255.f,c.green/255.f,c.blue/255.f,c.alpha/255.f}});}
        if(join){
            for(const auto index:geometry->indices)mesh.indices.push_back(base+index);
            if(!base){
                pendingScissor_=scissor_;pendingClip_=clip_;
                mesh.batches.push_back({0,0,{1,1,1,1},image});
            }
            mesh.batches.front().indexCount=static_cast<std::uint32_t>(mesh.indices.size());
            return;
        }
        mesh.indices.assign(geometry->indices.begin(),geometry->indices.end());
        mesh.batches.push_back({0,static_cast<std::uint32_t>(mesh.indices.size()),{1,1,1,1},image});
        struct ClearBatch {AtomicMesh& mesh;~ClearBatch(){mesh.batches.clear();}} clear{mesh};
        raster_.Draw(mesh,{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},scissor_?&clip_:nullptr);
    }
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String& path) override {
        // Resolve both RML members and unambiguous original crops before decoding.
        if(const auto region=pal4::rmlui::FindAtlasRegion(path)){
            size={region->logical_width,region->logical_height};
            return textures_.AddRegion(*region,[this](const std::string& pagePath){
                const auto image=pal4::rmlui::ReadUiTexture({},pagePath);
                if(!image)throw std::runtime_error("missing UI atlas page");
                return CreatePage(image->rgba,{int(image->width),int(image->height)});
            });
        }
        const auto image=path.starts_with("pal4-ui:")?atlases_.Read(path):pal4::rmlui::ReadUiTexture({},path);
        if(!image)return 0;
        const Rml::Vector2i upload{int(image->width),int(image->height)};
        size=upload;
        // Preserve Rml intrinsic logical dimensions while sampling the full
        // replacement. Crop syntax was already checked by OriginalAtlasReader.
        if(portable::quality::active && !portable::quality::active->tiles.empty() && path.starts_with("pal4-ui:")){
            auto rect=path.substr(path.find('?')+1);
            rect.erase(0,rect.find(',')+1);rect.erase(0,rect.find(',')+1);
            size={std::stoi(rect),std::stoi(rect.substr(rect.find(',')+1))};
        }
        return GenerateTexture(image->rgba,upload);
    }
    std::shared_ptr<Page> CreatePage(Rml::Span<const Rml::byte> bytes,Rml::Vector2i size) {
        if(size.x<=0||size.y<=0||bytes.size()!=std::size_t(size.x)*size.y*4)throw std::invalid_argument("invalid Vulkan UI texture");
        auto* raster=rw::Raster::create(size.x,size.y,32,rw::Raster::TEXTURE|rw::Raster::C8888);
        if(!raster||!raster->pixels){if(raster)raster->destroy();throw std::runtime_error("Vulkan UI raster allocation failed");}
        for(int y=0;y<size.y;++y)std::memcpy(raster->pixels+std::size_t(y)*raster->stride,bytes.data()+std::size_t(y)*size.x*4,std::size_t(size.x)*4);
        auto* image=rw::Texture::create(raster);if(!image){raster->destroy();throw std::runtime_error("Vulkan UI texture allocation failed");}
        auto page=std::make_shared<Page>();page->image=image;page->width=size.x;page->height=size.y;
        return page;
    }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> bytes,Rml::Vector2i size) override {
        return textures_.Add(CreatePage(bytes,size));
    }
    void ReleaseTexture(Rml::TextureHandle handle) override {
        const auto* texture=textures_.Find(handle);if(!texture)return;
        if(!pending_.batches.empty() && pending_.batches.front().texture==texture->page->image)Flush();
        textures_.Erase(handle);
    }
    void UpdateTexture(Rml::TextureHandle handle,Rml::Span<const Rml::byte> bytes,Rml::Vector2i size) {
        const auto* region=textures_.Find(handle);
        if(!region)throw std::invalid_argument("foreign Vulkan UI texture");
        auto* image=region->page->image;
        if(!image||!image->raster)throw std::invalid_argument("foreign Vulkan UI texture");
        auto* raster=image->raster;
        if(raster->width!=size.x||raster->height!=size.y||bytes.size()!=std::size_t(size.x)*size.y*4)
            throw std::invalid_argument("Vulkan UI texture update size mismatch");
        // Locking through the Vulkan raster driver bumps its revision stamp so
        // AtomicRaster re-uploads into the existing GPU image instead of
        // allocating a new texture and waiting on upload retirement.
        Flush();
        auto* pixels=raster->lock(0,rw::Raster::LOCKWRITE);
        if(!pixels)throw std::runtime_error("Vulkan UI raster lock failed");
        for(int y=0;y<size.y;++y)
            std::memcpy(pixels+std::size_t(y)*raster->stride,bytes.data()+std::size_t(y)*size.x*4,std::size_t(size.x)*4);
        raster->unlock(0);
    }
    void EnableScissorRegion(bool value) override {scissor_=value;}
    void SetScissorRegion(Rml::Rectanglei rect) override {
        const auto area=ProjectionViewport(device_);const int width=logicalWidth_?logicalWidth_:int(area.extent.width),height=logicalHeight_?logicalHeight_:int(area.extent.height);
        const int l=std::clamp(rect.Left(),0,width),r=std::clamp(rect.Right(),0,width);
        const int t=std::clamp(rect.Top(),0,height),b=std::clamp(rect.Bottom(),0,height);empty_=r<=l||b<=t;
        if(!empty_){const auto left=area.offset.x+int(std::floor(double(l)*area.extent.width/width));
            const auto right=area.offset.x+int(std::ceil(double(r)*area.extent.width/width));
            const auto top=area.offset.y+int(std::floor(double(t)*area.extent.height/height));
            const auto bottom=area.offset.y+int(std::ceil(double(b)*area.extent.height/height));
            clip_={{left,top},{std::uint32_t(right-left),std::uint32_t(bottom-top)}};}
    }
    void SetTransform(const Rml::Matrix4f* matrix) override {transformed_=matrix!=nullptr;if(matrix)transform_=*matrix;}
};
}
std::unique_ptr<Rml::RenderInterface> CreateRmlVulkanRenderer(Host& host,portable::RenderDevice& device,
    const std::filesystem::path& vertex,const std::filesystem::path& fragment,portable::UiReader reader) {
    return std::make_unique<Renderer>(host,device,vertex,fragment,std::move(reader));
}
void SetRmlVulkanLogicalSize(Rml::RenderInterface& renderer,int width,int height){
    auto* native=dynamic_cast<Renderer*>(&renderer);if(!native)throw std::invalid_argument("foreign Vulkan UI renderer");native->SetLogicalSize(width,height);
}
void UpdateRmlVulkanTexture(Rml::RenderInterface& renderer,std::uintptr_t texture,
                            std::span<const std::uint8_t> rgba,int width,int height){
    auto* native=dynamic_cast<Renderer*>(&renderer);if(!native)throw std::invalid_argument("foreign Vulkan UI renderer");
    native->UpdateTexture(texture,{rgba.data(),rgba.size()},{width,height});
}
}
