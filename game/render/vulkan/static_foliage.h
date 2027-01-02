#pragma once
#include "foliage_lod.h"
#include "librw_vulkan_device.h"
#include "vulkan_render_device.h"

namespace pal4::vulkan {
namespace foliage_detail {
struct DrawSignature {
    const portable::RenderDevice* device{};
    std::uint64_t frame{},pass{};
    portable::RenderCamera camera{};
    std::array<float,16> projection{};
    std::int32_t x{},y{};
    std::uint32_t width{},height{};
    int culling{};
    Color color{};
    bool operator==(const DrawSignature&) const=default;
};

inline bool StaticPipeline(rw::Atomic& atomic){
    const auto* driver=rw::engine?rw::engine->driver[rw::PLATFORM_VULKAN]:nullptr;
    auto* g=atomic.geometry;
    if(!driver || atomic.renderCB!=rw::Atomic::defaultRenderCB ||
       atomic.getPipeline()!=driver->defaultPipeline || !g || rw::Skin::get(g) ||
       !g->meshHeader || g->meshHeader->numMeshes!=1)return false;
    auto* mat=g->meshHeader->getMeshes()[0].material;
    return mat && mat->texture && mat->texture->raster &&
           rw::MatFX::getEffects(mat)==rw::MatFX::NOTHING;
}

struct PairBinding {
    FoliageLod* lod{};
    std::size_t index[2]{};
    rw::Atomic* atomic[2]{};
    RasterTextureStamp stamp{};
    FoliageDrawRecord<DrawSignature> record;

    bool Valid() const {
        for(int side=0;side<2;++side){
            auto& a=*atomic[side];
            if(!StaticPipeline(a) || !lod->Unchanged(index[side],a))return false;
        }
        // The builder proved the same actual texture for both. A write lock
        // can mutate its pixels without changing either the pointer or UVs.
        const auto* raster=atomic[0]->geometry->meshHeader->getMeshes()[0].material->texture->raster;
        const auto live=ReadRasterTextureStamp(*raster);
        return live.identity==stamp.identity && live.revision==stamp.revision;
    }
};
}

// Borrowed on the stack during TrySubmitCachedScene only. The captured
// SceneResources owns the clump and stable bindings until the queue drains.
struct FoliageSlot {
    foliage_detail::PairBinding* pair{};
    rw::Atomic* atomic{};
    std::uint64_t pass{};
    int culling{};

    FoliageDecision Before(portable::RenderDevice& device,std::uint64_t frame,
                           const std::array<float,16>& projection,const foliage_detail::Color& color) const {
        if(!pair || !atomic || !pass || !frame)return {};
        const auto index=pair->index[atomic==pair->atomic[0]?0:1];
        auto& lod=*pair->lod;
        const auto full=[&](){lod.Reset(index);pair->record.Clear();return FoliageDecision{};};
        if((atomic!=pair->atomic[0] && atomic!=pair->atomic[1]) || color!=foliage_detail::Color{255,255,255,255} ||
           SelectedRenderTarget(device) || IsShadowMaskPass(device))return full();
        const auto camera=device.observedCamera();
        if(!camera || camera->projection!=portable::RenderProjection::perspective ||
           !(camera->viewWindow[1]>0))return full();
        const auto viewport=ActiveViewport(device);
        const auto focal=float(viewport.extent.height)/(2.f*camera->viewWindow[1]);
        const auto preferred=lod.Preferred(index,camera->eye,camera->at,focal);
        if(preferred==FoliageLod::none || !lod.InView(index,projection) || !pair->Valid())return full();
        return pair->record.Before(index,preferred,{&device,frame,pass,*camera,projection,
            viewport.offset.x,viewport.offset.y,viewport.extent.width,viewport.extent.height,culling,color});
    }
};

struct StaticFoliage {
    FoliageLod lod;
    std::vector<foliage_detail::PairBinding> bindings;
    std::uint64_t pass{};

    template<class Nodes>
    void Bind(const FoliageLodBuilder& builder,Nodes& nodes){
        lod=builder.Build(nodes.size());
        if(!lod.PairCount())return;
        bindings.reserve(lod.PairCount());
        for(std::size_t i=0;i<nodes.size();++i){
            const auto mate=lod.Mate(i);
            if(mate==FoliageLod::none || mate<=i)continue;
            auto* a=nodes[i].atomic;
            auto* b=nodes[mate].atomic;
            const auto* raster=a->geometry->meshHeader->getMeshes()[0].material->texture->raster;
            const auto stamp=ReadRasterTextureStamp(*raster);
            if(!stamp.identity)continue;
            auto& pair=bindings.emplace_back();
            pair.lod=&lod;pair.index[0]=i;pair.index[1]=mate;
            pair.atomic[0]=a;pair.atomic[1]=b;pair.stamp=stamp;
            nodes[i].foliage=nodes[mate].foliage=&pair;
        }
    }
};
}
