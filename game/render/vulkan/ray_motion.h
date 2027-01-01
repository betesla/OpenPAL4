#pragma once
#include "render/vulkan/ray_geometry.h"
#include "render/vulkan/ray_materials.h"
#include <algorithm>
#include <bit>
#include <span>
namespace pal4::vulkan::ray {
// Gathering stops at the slot's per-frame budget. Reserve actor priority:
// world objects are submitted first on several platforms.
struct CastList {
    std::uint32_t limit{},dropped{},masked{},actorCount{},objectCount{};
    std::vector<Position> actors,objects;
    std::vector<HitRecord> actorHits,objectHits;
    bool shading{};
    void start(std::uint32_t n,bool capture=false){
        shading=capture;actorHits.clear();objectHits.clear();
        limit=n;dropped=masked=actorCount=objectCount=0;
        actors.clear();objects.clear();
    }
    bool fits(bool skin,std::size_t n)const noexcept{
        const auto used=skin?actors.size():objects.size();
        const std::size_t max=std::size_t(limit)*3;
        return used<=max && n<=max-used;
    }
    std::span<const Position> finish(){
        actorCount=static_cast<std::uint32_t>(actors.size()/3);
        objectCount=static_cast<std::uint32_t>(objects.size()/3);
        if(actorCount+objectCount>limit){
            dropped+=actorCount+objectCount-limit;
            objectCount=limit-actorCount;
        }
        actors.insert(actors.end(),objects.begin(),objects.begin()+3*objectCount);
        if(shading)actorHits.insert(actorHits.end(),objectHits.begin(),objectHits.begin()+objectCount);
        return actors;
    }
    static std::uint32_t fingerprint(std::span<const Position> points)noexcept{
        std::uint32_t value=2166136261u;
        for(auto& p:points)for(float c:p)value=(value^std::bit_cast<std::uint32_t>(c))*16777619u;
        return value;
    }
};
inline Position transform(const Position& point,const std::array<float,16>& matrix){
    Position result{};
    for(unsigned k=0;k<3;++k){
        result[k]=point[0]*matrix[k]+point[1]*matrix[4+k]+point[2]*matrix[8+k]+matrix[12+k];
        if(!std::isfinite(result[k]))throw std::invalid_argument("nonfinite caster LTM");
    }
    return result;
}
}
