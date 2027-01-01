#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pal4::vulkan::ray {
using Position=std::array<float,3>;
static_assert(sizeof(Position)==12);

// Bound pending CPU geometry separately from device allocations. Never
// silently truncate a world: missing occluders are worse than raster fallback.
constexpr std::uint64_t MiB=1024ull*1024;
constexpr std::uint64_t maxVertices=48*MiB/sizeof(Position);
constexpr std::uint64_t deviceLimit=128*MiB;
constexpr bool fits(std::uint64_t amount,std::uint64_t held,std::uint64_t heapHeld,
                    std::uint64_t heapSize,std::uint64_t budget,std::uint64_t used)noexcept{
    if(!amount || held>deviceLimit || amount>deviceLimit-held)return false;
    const auto limit=heapSize/8;
    if(heapHeld>limit || amount>limit-heapHeld)return false;
    return !budget || (used<budget && amount<=(budget-used)/2);
}
constexpr std::uint64_t aligned(std::uint64_t address,std::uint64_t alignment){
    if(!alignment || (alignment&(alignment-1)) ||
       address>std::numeric_limits<std::uint64_t>::max()-(alignment-1))
        throw std::invalid_argument("ray address alignment");
    return (address+alignment-1)&~(alignment-1);
}
struct Geometry {
    std::vector<Position> points;
    std::vector<std::size_t> solid;
    template<class Scene,class Alpha> void capture(const Scene& source,const Alpha& alpha,std::uint64_t maxTriangles){
        if(alpha.size()!=source.draws.size())throw std::invalid_argument("ray materials");
        std::size_t n{};
        for(std::size_t i=0;i<source.draws.size();++i){
            const auto& draw=source.draws[i];
            if(alpha[i] || !draw.count)continue;
            if(draw.count%3 || draw.first>source.vertices.size() || draw.count>source.vertices.size()-draw.first ||
               draw.count>maxVertices-n)throw std::invalid_argument("ray triangle range");
            solid.push_back(i);n+=draw.count;
        }
        if(!n || n/3>maxTriangles)throw std::invalid_argument("empty or oversized ray scene");
        points.reserve(n);
        for(auto i:solid){
            const auto& draw=source.draws[i];
            for(std::size_t j=0;j<draw.count;++j){
                const auto& p=source.vertices[std::size_t(draw.first)+j].position;
                if(!(std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])))
                    throw std::invalid_argument("nonfinite ray geometry");
                points.push_back({p[0],p[1],p[2]});
            }
        }
    }
    template<class Appearances> bool compatible(const Appearances& a)const noexcept{
        if(!a.empty())for(auto i:solid)
            if(i>=a.size() || !a[i].visible || !(a[i].color[3]>=1.f))return false;
        return true;
    }
};
struct Lifetime {
    bool submitted{};
    bool building{};
    bool includeBuild()const noexcept{return !submitted;}
    void accept()noexcept{if(!submitted){building=true;submitted=true;}}
    bool complete()noexcept{
        if(!building)return false;
        building=false;return true;
    }
};
}
