#pragma once
#include "render/vulkan/directional_frame.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <new>

namespace pal4::vulkan::receivers {
// Receiver budgets are independent of the caster BLAS. Do not spend all of
// the character budget on objects encountered earlier in scene submission.
struct Budget {
    unsigned triangles{}, vertices{}, draws{};
    bool fits(std::size_t indices,std::size_t count,std::size_t batches)const noexcept{
        return batches && batches<=draws && count && count<=vertices &&
               indices && !(indices%3) && indices/3<=triangles;
    }
    void take(std::size_t indices,std::size_t count,std::size_t batches)noexcept{
        triangles-=unsigned(indices/3); vertices-=unsigned(count);draws-=unsigned(batches);
    }
};
using Vec=std::array<float,3>;
struct Envelope {
    Vec low{1.e30f,1.e30f,1.e30f},high{-1.e30f,-1.e30f,-1.e30f};
    void add(const Vec& v)noexcept{
        for(unsigned k=0;k<3;++k){
            low[k]=std::min(low[k],v[k]);high[k]=std::max(high[k],v[k]);
        }
    }
};
struct Proxy {
    std::array<float,4> center{},inverse{};
};
struct Hulls {
    std::array<Proxy,8> values{};
    std::array<bool,8> skinned{};
    std::uint32_t count{},objectCount{},triangleCount{};
    // Bounded full meshes only: never present sampled triangles as a complete blocker.
    std::array<std::array<std::uint32_t,4>,8> exactRanges{};
    std::array<std::array<float,4>,384> exactVertices{};
    template<class Mesh> bool exact(unsigned hull,const Mesh& mesh) noexcept {
        if(hull>=count || exactRanges[hull][1] || mesh.batches.empty())return false;
        std::size_t triangles=0;
        for(const auto& b:mesh.batches){
            if(!b.indexCount)continue;
            // No masked, blended or environment geometry in an opaque blocker.
            // Single-bone rigid actors also use Skin's implicit GREATER 0.
            // With no alpha sampler and every alpha exactly one, it cannot
            // discard. Never extend this exception to a texture or blend.
            const bool passThrough=skinned[hull] && b.alphaCutoff==0.f && !b.texture && !b.lightTexture &&
                                    !b.environmentTexture && b.color[3]==1.f;
            if(b.environment || b.sky || !(b.color[3]>=1.f) || b.blend>0 || !(b.alphaCutoff<0.f || passThrough) ||
               b.indexCount%3 || std::size_t(b.firstIndex)>mesh.indices.size() ||
               b.indexCount>mesh.indices.size()-std::size_t(b.firstIndex))return false;
            triangles+=b.indexCount/3;
            if(triangles>128u-triangleCount)return false;
        }
        if(!triangles)return false;
        const auto first=triangleCount;
        for(const auto& b:mesh.batches)for(std::size_t i=b.firstIndex;i<std::size_t(b.firstIndex)+b.indexCount;++i){
            const auto index=mesh.indices[i];
            if(index>=mesh.vertices.size())return false;
            const auto& vertex=mesh.vertices[index];
            if(!(vertex.color[3]>=1.f) || (b.alphaCutoff==0.f && vertex.color[3]!=1.f))return false;
            const auto& v=vertex.position;
            if(!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))return false;
        }
        auto vertex=first*3u;
        for(const auto& b:mesh.batches)for(std::size_t i=b.firstIndex;i<std::size_t(b.firstIndex)+b.indexCount;++i){
            const auto& v=mesh.vertices[mesh.indices[i]].position;
            exactVertices[vertex++]={v[0],v[1],v[2],0.f};
        }
        triangleCount+=static_cast<std::uint32_t>(triangles);
        exactRanges[hull]={first,static_cast<std::uint32_t>(triangles),0,0};
        return true;
    }
    // Reject terrain/large facades and very narrow geometry. Only approximate
    // nearby chunky occluders, never full buildings with invisible interiors.
    static bool shape(const Envelope& e,bool skin,Proxy& p)noexcept{
        float longest=0,shortest=1.e9f;
        for(unsigned k=0;k<3;++k){
            const float half=.5f*(e.high[k]-e.low[k]);
            if(!(half>=1.f && half<=220.f))return false;
            longest=std::max(longest,half); shortest=std::min(shortest,half);
            p.center[k]=.5f*(e.low[k]+e.high[k]);
            p.inverse[k]=1.f/half;
        }
        if(shortest*10.f<longest)return false;
        p.inverse[3]=1.f/shortest;
        p.center[3]=skin?.78f:.65f;
        return true;
    }
    bool add(const Envelope& e,bool skin)noexcept{
        if(count==values.size() || (!skin && objectCount>=3))return false;
        Proxy p;
        if(!shape(e,skin,p))return false;
        skinned[count]=skin;
        values[count++]=p;
        if(!skin)++objectCount;
        return true;
    }
    // Returns the slot of a newly committed exact range, or -1 for proxy
    // only/rejected. Never evict exact ranges, change quotas or reorder draws.
    template<class Mesh> int offer(const Envelope& e,bool skin,const Mesh& mesh,bool raster)noexcept{
        const auto next=count;
        if(add(e,skin))return raster && exact(next,mesh)?int(next):-1;
        if(!raster || triangleCount>=128 || (count<values.size() && (skin || objectCount<3)))return -1;
        Proxy p;
        if(!shape(e,skin,p))return -1;
        for(auto i=count;i>0;){
            --i;
            if(skinned[i]!=skin || exactRanges[i][1])continue;
            if(!exact(i,mesh))return -1;
            values[i]=p;
            return int(i);
        }
        return -1;
    }
};
struct AuditItem { std::uint64_t asset{}; std::uint32_t atomic{}; Vec low{},high{}; };
struct Group {
    std::unique_ptr<std::array<AuditItem,8>> audit;
    Budget budgets[2];
    Hulls hulls;
    void (*publish)(DirectionalReadback&,const Hulls&,const std::array<AuditItem,8>*)noexcept{};
    void start(unsigned limit,bool observe)noexcept{
        audit.reset(observe?new(std::nothrow) std::array<AuditItem,8>{}:nullptr);
        budgets[0]={limit/2,limit,256};
        budgets[1]={limit-limit/2,limit*2,512};
        hulls.count=hulls.objectCount=hulls.triangleCount=0;
        hulls.exactRanges={};
        publish=nullptr;
    }
    void commit(DirectionalFrame& f)const noexcept{
        if(publish && f.report)publish(*f.report,hulls,audit.get());
        if(publish && f.bounce && f.bounce!=f.report)publish(*f.bounce,hulls,audit.get());
    }
};
struct Context {
    const void* host{};
    Group sun,points;
    Budget material;
    unsigned mask{};
    float kind{};
    void start(const void* owner,const DirectionalFrame& day,const DirectionalFrame* lamps)noexcept{
        const auto a=day.light.enabled()?day.light.dynamicTriangles:0u;
        const auto b=lamps?lamps->light.dynamicTriangles:0u;
        material={262144,393216,512};
        host=(a||b)?owner:nullptr;
        if(host){sun.start(a,day.light.audit && auditFrameKey.frame);points.start(b,lamps && lamps->light.audit && auditFrameKey.frame);mask=0;kind=0;}
    }
    void clear(const void* owner)noexcept{if(owner==host){host=nullptr;sun.audit.reset();points.audit.reset();}}
};
inline thread_local Context current;
struct Draw {
    Draw(unsigned mask,bool skin)noexcept{
        current.mask=mask;
        current.kind=skin?1.f:2.f;
    }
    Draw(const Draw&)=delete;
    ~Draw(){current.mask=0;current.kind=0;}
};
}
