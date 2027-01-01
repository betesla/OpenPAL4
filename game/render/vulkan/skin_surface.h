#pragma once
#include "render/skin_material.h"
#include "render/vulkan/atomic_mesh.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pal4::vulkan::surface {
using Vec=std::array<float,3>;
using Material=portable::skin::Material;
inline Vec sub(Vec a,Vec b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline float dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec cross(Vec a,Vec b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline Vec unit(Vec a,Vec fallback={}){
    const float n=std::sqrt(dot(a,a));
    return n>1.e-9f && std::isfinite(n)?Vec{a[0]/n,a[1]/n,a[2]/n}:fallback;
}
// Only in the transient posed copy. Packed bones/weights have already
// been consumed; no change to the atomic vertex layout or cached geometry.
inline bool prepare(AtomicMesh& m){
    for(auto& v:m.vertices)v.environmentColor={};
    for(const auto& b:m.batches){
        const auto end=std::size_t(b.firstIndex)+b.indexCount;
        if(b.indexCount%3 || end>m.indices.size())return false;
        Vec average{};
        for(std::size_t i=b.firstIndex;i<end;i+=3){
            auto& a=m.vertices.at(m.indices[i]);
            auto& t=m.vertices.at(m.indices[i+1]);
            auto& u=m.vertices.at(m.indices[i+2]);
            const auto n=cross(sub(t.position,a.position),sub(u.position,a.position));
            for(unsigned j=0;j<3;++j){
                average[j]+=n[j];
                for(auto* v:{&a,&t,&u})v->environmentColor[j]+=n[j];
            }
        }
        const auto* material=portable::skin::resolve(b.texture);
        if(!b.indexCount || !material || material->kind!=Material::eye)continue;
        // Geometric cornea coordinates, independent of a constant white UV.
        // A model-specific optical rig is not inferred from a texture name.
        const Vec front=unit(average,{0,0,1});
        const Vec right=unit(cross({0,1,0},front),{1,0,0});
        const Vec up=unit(cross(front,right),{0,1,0});
        const auto origin=m.vertices[m.indices[b.firstIndex]].position;
        float xmin=0,xmax=0,ymin=0,ymax=0;
        for(std::size_t i=b.firstIndex;i<end;++i){
            auto d=sub(m.vertices[m.indices[i]].position,origin);
            auto x=dot(d,right),y=dot(d,up);
            xmin=std::min(xmin,x);xmax=std::max(xmax,x);
            ymin=std::min(ymin,y);ymax=std::max(ymax,y);
        }
        const float diameter=std::max({xmax-xmin,ymax-ymin,1.e-6f});
        for(std::size_t i=b.firstIndex;i<end;++i){
            auto& v=m.vertices[m.indices[i]];
            auto d=sub(v.position,origin);
            v.lightUv={.5f+(dot(d,right)-.5f*(xmax+xmin))/diameter,
                       .5f-(dot(d,up)-.5f*(ymax+ymin))/diameter};
        }
    }
    for(auto& v:m.vertices){
        auto& n=v.environmentColor;
        auto u=unit({n[0],n[1],n[2]});
        n={u[0],u[1],u[2],0.f};
    }
    return true;
}
struct Block {
    std::array<float,16> mvp;
    Vec eye;
    std::uint32_t flags;
    std::array<std::uint32_t,4> params;
    std::uint32_t center,lens,tint,fog;
    float cutoff,fogA,fogB,reserved;
};
static_assert(sizeof(Block)==128);
inline std::uint32_t rgba(float a,float b,float c,float d){
    auto q=[](float x){return std::uint32_t(x>0?std::min(1.f,x)*255.f+.5f:0.f);};
    return q(a)|(q(b)<<8)|(q(c)<<16)|(q(d)<<24);
}
inline std::uint32_t pair(float a,float b){
    return std::uint32_t(65535.f*a+.5f)|(std::uint32_t(65535.f*b+.5f)<<16);
}
template<class Constants> Block pack(const Constants& c,const Material& m,Vec eye,bool perspective,bool srgb){
    const auto& t=c.material;
    const int mode=c.fogMode&7;
    Block block{c.mvp,eye,std::uint32_t(m.kind)|(m.zones?4u:0u)|(m.detail?8u:0u)|
                (perspective?16u:0u)|(srgb?32u:0u)|(c.sky<0?64u:0u)|(std::uint32_t(c.fogMode)<<8),
                {rgba(m.mix,m.roughness,m.metallic,m.sheen),rgba(m.normal*.25f,m.knit*.5f,m.density*.125f,m.nacre*.5f),
                 rgba(m.gilt*.5f,m.studio*.25f,m.coat*.5f,m.scatter),rgba((m.ior-1.f)/1.5f,m.depth,m.wetness,m.occlusion)},
                pair(m.center[0],m.center[1]),pair(m.iris,m.pupil),rgba(t[0],t[1],t[2],t[3]),
                rgba(c.fogR,c.fogG,c.fogB,1),c.alphaCutoff,mode==4?c.fogStart:c.fogDensity,
                mode==4?c.fogEnd:c.fogFactor,0};
    return block;
}
}
