#include "vulkan_shadow_projection.h"
#include "atomic_raster.h"
#include "core/scene/camera_collision_render.h"
#include "render/librw/librw_shadow_projection_math.h"
#include <cmath>
#include <stdexcept>

namespace pal4::vulkan {
namespace {
using portable::EffectBlendFactor;

portable::EffectRenderState ProjectionState(EffectBlendFactor destination) {
    portable::EffectRenderState state;
    state.source=EffectBlendFactor::zero;
    state.destination=destination;
    return state;
}

class Raster final {
public:
    Raster(Host& host,portable::RenderDevice& device,const std::filesystem::path& vertex,
           const std::filesystem::path& fragment,EffectBlendFactor destination)
        :device_(device),state_(ProjectionState(destination)),raster_(host,device,vertex,fragment,false,&state_) {}

    void Draw(const AtomicMesh& mesh,const VulkanRenderTexture& mask) {
        const auto frame=device_.info().framesBegun;
        if(frame_!=frame){raster_.Begin();frame_=frame;}
        raster_.DrawWithRenderTexture(mesh,CurrentViewProjection(device_),mask);
    }
private:
    portable::RenderDevice& device_;
    portable::EffectRenderState state_;
    AtomicRaster raster_;
    std::uint64_t frame_{};
};

class Sink final : public portable::ShadowProjectionSink {
public:
    Sink(Raster& darken,Raster& multiply,const VulkanRenderTexture& mask)
        :darken_(darken),multiply_(multiply),mask_(mask) {}

    std::uint32_t SetDeviceState(std::uint32_t state,std::uint32_t value) override {
        // CameraCollisionRender restores its defaults after drawing. Vulkan
        // binds a separate pipeline, so later draws bind their own states.
        switch(state) {
        case 1: if(value==1)return 1;break;
        case 2: if(value==3)return 1;break;
        case 8: if(value<=1)return 1;break;
        case 9: if(value==2)return 1;break;
        case 10: if(value==1 || value==5)return 1;break;
        case 11:
            if(value==3){selected_=&multiply_;return 1;}
            if(value==4){selected_=&darken_;return 1;}
            if(value==6)return 1;
            break;
        case 12: if(value==1)return 1;break;
        }
        throw std::logic_error("unsupported Vulkan shadow projection state");
    }
    bool Transform(std::span<const CollisionImmediateVertex> source,std::uint32_t flags) override {
        if(flags!=25 || source.empty() || source.size()>1500 || source.size()%3 || !mesh_.vertices.empty())
            throw std::logic_error("invalid Vulkan shadow projection batch");
        mesh_.vertices.reserve(source.size());
        mesh_.indices.reserve(source.size());
        const auto component=[](std::uint32_t packed,unsigned shift){return float((packed>>shift)&255)/255.f;};
        for(const auto& in:source) {
            if(!std::isfinite(in.x)||!std::isfinite(in.y)||!std::isfinite(in.z)||
               !std::isfinite(in.u)||!std::isfinite(in.v))
                throw std::runtime_error("nonfinite Vulkan shadow projection vertex");
            mesh_.indices.push_back(static_cast<std::uint32_t>(mesh_.vertices.size()));
            // Vulkan uses the same negative camera X as the mask projection.
            mesh_.vertices.push_back({{in.x,in.y,in.z},{in.u,in.v},
                {component(in.color,16),component(in.color,8),component(in.color,0),component(in.color,24)}});
        }
        mesh_.batches={{0,static_cast<std::uint32_t>(source.size()),{1,1,1,1},nullptr}};
        return true;
    }
    void Draw(std::uint32_t primitive) override {
        if(!selected_ || primitive!=3 || mesh_.vertices.empty())
            throw std::logic_error("invalid Vulkan shadow projection draw");
        selected_->Draw(mesh_,mask_);
        ++stats.batches;
        stats.vertices+=static_cast<std::uint32_t>(mesh_.vertices.size());
    }
    void End() override {
        mesh_.vertices.clear();
        mesh_.indices.clear();
    }
    std::uint32_t GetRenderState(std::uint32_t state) override {
        if(state!=28)throw std::logic_error("unknown Vulkan shadow projection render state");
        return fog_;
    }
    void SetRenderState(std::uint32_t state,std::uint32_t value) override {
        if(state!=28)throw std::logic_error("unknown Vulkan shadow projection render state");
        fog_=value;
    }
    void Statistic(std::uint32_t triangles) override {stats.triangles=triangles;}
    portable::ShadowProjectionStats stats;
private:
    Raster& darken_;
    Raster& multiply_;
    const VulkanRenderTexture& mask_;
    Raster* selected_{};
    AtomicMesh mesh_;
    std::uint32_t fog_{};
};

class Projection final {
public:
    Projection(Host& host,portable::RenderDevice& device,const std::filesystem::path& vertex,
               const std::filesystem::path& fragment)
        :darken_(host,device,vertex,fragment,EffectBlendFactor::inverse_source_color),
         multiply_(host,device,vertex,fragment,EffectBlendFactor::source_color),
         math_(graphics::CreateLibrwShadowProjectionMath()) {}

    portable::ShadowProjectionStats Draw(const VulkanRenderTexture& mask,const portable::ShadowProjectionInput& input,
                                         const portable::ShadowProjectionQuery& query) {
        Sink sink(darken_,multiply_,mask);
        portable::ShadowProjection pass(*math_,sink,query);
        pass.Render(input);
        return sink.stats;
    }
private:
    Raster darken_,multiply_;
    std::unique_ptr<portable::ShadowProjectionMath> math_;
};
}

void InstallShadowProjection(Host& host,portable::RenderDevice& device,const std::filesystem::path& vertex,
                             const std::filesystem::path& fragment) {
    auto projection=std::make_shared<Projection>(host,device,vertex,fragment);
    SetShadowProjectionDraw(device,[projection](const auto& mask,const auto& input,const auto& query) {
        return projection->Draw(mask,input,query);
    });
}
}
