#pragma once

#include "core/scene/bsp_world_source.h"
#include "core/scene/scene.h"
#include <cmath>
#include <map>
#include <stdexcept>

namespace pal4::graphics {

// The BSP loader flattens each sector by material, preserving the first-seen
// material order and triangle order within each group. Keep that association
// without changing Vertex or its historical serialized transports.
class BspNormalUpload {
public:
    using Normal=std::array<float,3>;
    explicit BspNormalUpload(const portable::Scene& scene):draws_(scene.draws.size()){
        if(!scene.bsp_source)return;
        for(const auto& sector:scene.bsp_source->sectors){
            std::vector<Normal> normals(sector.vertices.size());
            if(sector.normals){
                if(sector.normals->size()!=normals.size())throw std::runtime_error("BSP normal count differs from vertices");
                for(std::size_t i=0;i<normals.size();++i)for(unsigned axis=0;axis<3;++axis){
                    const auto raw=sector.normals->at(i)[axis];
                    normals[i][axis]=float(int(raw)-(raw>=128?256:0))/128.f;
                }
            }
            std::map<std::uint16_t,std::size_t> groups;
            std::vector<std::vector<std::uint16_t>> indices;
            for(const auto& triangle:sector.triangles){
                const auto [group,inserted]=groups.try_emplace(triangle.material,indices.size());
                if(inserted)indices.emplace_back();
                auto& out=indices[group->second];
                const auto& t=triangle.vertices;
                for(auto index:t)if(index>=normals.size())throw std::runtime_error("BSP normal triangle index out of range");
                out.insert(out.end(),t.begin(),t.end());
                if(!sector.normals){
                    const auto& a=sector.vertices[t[0]];const auto& b=sector.vertices[t[1]];const auto& c=sector.vertices[t[2]];
                    const Normal p{b[0]-a[0],b[1]-a[1],b[2]-a[2]},q{c[0]-a[0],c[1]-a[1],c[2]-a[2]};
                    const Normal n{p[1]*q[2]-p[2]*q[1],p[2]*q[0]-p[0]*q[2],p[0]*q[1]-p[1]*q[0]};
                    for(auto index:t)for(unsigned axis=0;axis<3;++axis)normals[index][axis]+=n[axis];
                }
            }
            if(indices.size()!=sector.drawCount||sector.firstDraw>draws_.size()||indices.size()>draws_.size()-sector.firstDraw)
                throw std::runtime_error("BSP normal upload changed the material draw grouping");
            for(auto& n:normals){
                const auto length=std::hypot(n[0],n[1],n[2]);
                if(std::isfinite(length)&&length>0)for(auto& v:n)v/=length;else n={};
            }
            for(std::size_t i=0;i<indices.size();++i){
                const auto draw=sector.firstDraw+i;
                if(indices[i].size()!=scene.draws[draw].count)throw std::runtime_error("BSP normal upload draw size differs");
                auto& out=draws_[draw];out.reserve(indices[i].size());
                for(auto index:indices[i])out.push_back(normals[index]);
            }
        }
    }
    const auto& At(std::size_t draw)const{return draws_.at(draw);}
private:
    std::vector<std::vector<Normal>> draws_;
};

} // namespace pal4::graphics
