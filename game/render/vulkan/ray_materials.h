#pragma once
#include "render/vulkan/ray_geometry.h"
#include <algorithm>
#include <span>
namespace pal4::vulkan::ray {
// Exactly one record per BLAS primitive, in the same order as vertex upload.
// World normal and three low-frequency material samples (packed UNORM8 RGB).
using HitRecord=std::array<std::uint32_t,4>;
static_assert(sizeof(HitRecord)==16);
constexpr auto materialLimit=16*MiB/sizeof(HitRecord);
struct Texels {
    const std::uint8_t* pixels{};
    int width{},height{},stride{};
    bool wrapU{},wrapV{};
    Position sample(float u,float v)const noexcept{
        if(!pixels || width<=0 || height<=0 || stride<4ll*width ||
           !std::isfinite(u) || !std::isfinite(v))return {1.f,1.f,1.f};
        auto index=[](float x,int n,bool wrap){
            x=wrap?x-std::floor(x):std::clamp(x,0.f,1.f);
            return std::min(static_cast<std::size_t>(n-1),static_cast<std::size_t>(x*n));
        };
        const auto* ptr=pixels+index(v,height,wrapV)*stride+4*index(u,width,wrapU);
        return {ptr[0]/255.f,ptr[1]/255.f,ptr[2]/255.f};
    }
};
inline std::uint32_t pack(Position value)noexcept{
    std::uint32_t result=0;
    for(unsigned i=0;i<3;++i)if(std::isfinite(value[i]))
        result|=static_cast<std::uint32_t>(std::clamp(value[i],0.f,1.f)*255+.5f)<<(8*i);
    return result;
}
struct SurfaceCorner {std::array<float,2> uv;Position color;};
inline HitRecord describe(const Position* tri,const std::array<SurfaceCorner,3>& corner,
                          const Texels& tex,const float* tint)noexcept{
    Position u{},v{},n{};
    for(unsigned i=0;i<3;++i){u[i]=tri[1][i]-tri[0][i];v[i]=tri[2][i]-tri[0][i];}
    float len=0;
    for(unsigned i=0;i<3;++i){
        unsigned j=(i+1)%3,k=(i+2)%3;
        n[i]=u[j]*v[k]-u[k]*v[j];len+=n[i]*n[i];
    }
    if(!(len>0) || !std::isfinite(len))return {};
    len=std::sqrt(len);for(auto& c:n)c=.5f+.5f*c/len;
    HitRecord result{pack(n)};
    for(unsigned i=0;i<3;++i){
        auto coordinate=[&](unsigned k){return .75f*corner[i].uv[k]+
            .125f*(corner[(i+1)%3].uv[k]+corner[(i+2)%3].uv[k]);};
        auto rgb=tex.sample(coordinate(0),coordinate(1));
        for(unsigned k=0;k<3;++k)rgb[k]*=corner[i].color[k]*tint[k];
        result[i+1]=pack(rgb);
    }
    return result;
}
template<class Scene,class Uv,class Image>
void collect(std::vector<HitRecord>& result,const Geometry& geom,const Scene& scene,const Uv& uv,Image image){
    if(geom.points.size()/3>materialLimit)return;
    std::vector<HitRecord> data;
    data.reserve(geom.points.size()/3);
    for(auto i:geom.solid){
        const auto& draw=scene.draws[i];
        auto tex=image(draw.diffuse);
        for(std::size_t j=0;j<draw.count;j+=3){
            std::array<SurfaceCorner,3> corners{};
            for(std::size_t k=0;k<3;++k){
                auto index=std::size_t(draw.first)+j+k;
                const auto& c=scene.vertices[index].color;
                corners[k]={uv.At(index),{c[0],c[1],c[2]}};
            }
            data.push_back(describe(geom.points.data()+3*data.size(),corners,tex,draw.color));
        }
    }
    result=std::move(data);
}
}
