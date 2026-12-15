#pragma once
#include "core/scene/scene.h"
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::graphics {
// Original M01/2 carries the exact all-ones UV pair. D3D9 RtkWorldLtMap
// controls establish sampling at UV (0,0) for the WHOLE triangle, not
// merely its invalid corners. Adapt the expanded upload; never edit source BSP.
class BspDiffuseUvUpload {
public:
    explicit BspDiffuseUvUpload(const portable::Scene& scene,bool allowAdditionalOriginalMarkers=false)
        : scene_(scene), zero_(scene.vertices.size()), draws_(scene.draws.size()) {
        std::vector<bool> sentinel(scene.vertices.size()),positive(scene.vertices.size());
        for(std::size_t i=0;i<scene.vertices.size();++i){
            const auto& uv=scene.vertices[i].uv0;
            const auto u=std::bit_cast<std::uint32_t>(uv[0]),v=std::bit_cast<std::uint32_t>(uv[1]);
            positive[i]=allowAdditionalOriginalMarkers && u==0x7fffffffu && u==v;
            // M07/11 stores these additional paired UV0 markers in the original BSP.
            // They are not a general license to accept NaNs in model or lightmap UVs.
            const auto lowByte=u & 0xffu;
            const bool m07Marker=allowAdditionalOriginalMarkers && u==v &&
                (u==0xffffffe3u || (lowByte>=0x2fu && lowByte<=0x43u &&
                    u==(0xffff0000u | (lowByte<<8) | lowByte)));
            sentinel[i]=(u==0xffffffffu && u==v) || positive[i] || m07Marker;
            if((!std::isfinite(uv[0])||!std::isfinite(uv[1]))&&!sentinel[i])
                throw std::runtime_error("librw bridge: non-finite UV vertex="+std::to_string(i)+
                    " bits="+std::to_string(std::bit_cast<std::uint32_t>(uv[0]))+","+
                    std::to_string(std::bit_cast<std::uint32_t>(uv[1]))+
                    " bsp="+std::to_string(bool(scene.bsp_source))+" dff="+std::to_string(bool(scene.dff_source)));
        }
        for(std::size_t d=0;d<scene.draws.size();++d){
            const auto& draw=scene.draws[d];
            if(draw.first>scene.vertices.size()||draw.count>scene.vertices.size()-draw.first||draw.count%3)
                throw std::runtime_error("librw bridge: invalid triangle-list draw range");
            for(std::size_t t=draw.first;t<std::size_t(draw.first)+draw.count;t+=3){
                if(!sentinel[t]&&!sentinel[t+1]&&!sentinel[t+2])continue;
                if(!scene.bsp_source||scene.dff_source||draw.diffuse<0||draw.lightmap<0)
                    throw std::runtime_error("librw bridge: non-finite UV outside original dual-texture BSP");
                const unsigned positiveCount=unsigned(positive[t])+unsigned(positive[t+1])+unsigned(positive[t+2]);
                if(positiveCount){++positiveTriangles_;if(positiveCount!=3)++mixedPositiveTriangles_;}
                for(const auto& animation:draw.uv_animations)if(!animation.empty())
                    throw std::runtime_error("librw bridge: non-finite BSP UV animation unsupported");
                zero_[t]=zero_[t+1]=zero_[t+2]=true;draws_[d]=true;
            }
        }
        for(std::size_t i=0;i<sentinel.size();++i)if(sentinel[i]&&!zero_[i])
            throw std::runtime_error("librw bridge: unreferenced non-finite UV");
    }
    std::array<float,2> At(std::size_t i) const {
        if(zero_[i])return {0,0};
        return {scene_.vertices[i].uv0[0],scene_.vertices[i].uv0[1]};
    }
    const std::vector<bool>& Draws() const { return draws_; }
    std::size_t PositiveTriangles() const noexcept { return positiveTriangles_; }
    std::size_t MixedPositiveTriangles() const noexcept { return mixedPositiveTriangles_; }
    static void ValidateTransform(bool constant,const portable::UvTransform& uv){
        if(constant&&uv!=portable::kIdentityUv)
            throw std::runtime_error("librw bridge: non-finite BSP UV transform unsupported");
    }
private:
    const portable::Scene& scene_;
    std::vector<bool> zero_,draws_;
    std::size_t positiveTriangles_{},mixedPositiveTriangles_{};
};
}
