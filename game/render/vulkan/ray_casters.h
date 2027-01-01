#pragma once
#include "render/vulkan/ray_motion.h"
#include "render/vulkan/skin_cutout_group.h"

namespace pal4::vulkan::ray {
// DrawMesh still owns the per-atomic palette and LTM. SkinRun::Append later
// merges material ranges, adjusts bone indices, and discards the individual LTM.
struct VertexTint {Texels operator()(const AtomicBatch&)const noexcept{return {};}};
template<class Opaque,class Texture=VertexTint> void gather(CastList& dst,const AtomicMesh& mesh,bool skin,
        std::span<const std::array<float,4>> rows,Opaque opaque,Texture texture={})noexcept{
    if(!dst.limit || rows.size()%3 || (!skin && !rows.empty()))return;
    auto& output=skin?dst.actors:dst.objects;
    auto& materials=skin?dst.actorHits:dst.objectHits;
    for(const auto& b:mesh.batches){
        if(!b.indexCount || b.sky || !(b.color[3]>=.95f) || (!skin && b.blend>0))continue;
        if(b.indexCount%3 || b.firstIndex>mesh.indices.size() || b.indexCount>mesh.indices.size()-b.firstIndex ||
           !dst.fits(skin,b.indexCount)){dst.dropped+=b.indexCount/3;continue;}
        const auto mark=output.size();
        try{
            const auto tex=dst.shading?texture(b):Texels{};
            const auto end=std::size_t(b.firstIndex)+b.indexCount;
            for(std::size_t i=b.firstIndex;i<end;i+=3){
                const auto& a=mesh.vertices.at(mesh.indices[i]);
                const auto& c=mesh.vertices.at(mesh.indices[i+1]);
                const auto& d=mesh.vertices.at(mesh.indices[i+2]);
                if(!(a.color[3]>=.9f && c.color[3]>=.9f && d.color[3]>=.9f) || !opaque(b,a,c,d)){
                    ++dst.masked;continue;
                }
                for(const auto* v:{&a,&c,&d})
                    output.push_back(transform(SkinCoveragePosition(*v,rows),mesh.objectToWorld));
                if(dst.shading){
                    auto corner=[](const AtomicVertex& v){return SurfaceCorner{v.uv,{v.color[0],v.color[1],v.color[2]}};};
                    materials.push_back(describe(output.data()+output.size()-3,
                        {corner(a),corner(c),corner(d)},tex,b.color.data()));
                }
            }
        }catch(...){
            output.resize(mark);if(dst.shading)materials.resize(mark/3);dst.dropped+=b.indexCount/3;
        }
    }
}
}
