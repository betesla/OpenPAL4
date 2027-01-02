#include "render/vulkan/skin_range_cache.h"
#include "render/vulkan/skin_draw_run.h"
#include "render/vulkan/scene_lod.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main(){
    using namespace pal4::vulkan;
    static_assert(GroupDistantSkin(127,451.f*451.f));
    static_assert(!GroupDistantSkin(3,450.f*450.f));
    static_assert(!GroupDistantSkin(128,800.f*800.f));
    static_assert(!GroupDistantSkin(245,900.f*900.f));
    std::array<float,16> mvp{};
    mvp[5]=2.f;
    mvp[11]=1.f;
    mvp[15]=600.f;
    assert(!SmallProjectedSkin(mvp,720,120));
    mvp[15]=700.f;
    assert(SmallProjectedSkin(mvp,720,120));
    assert(!SmallProjectedSkin(mvp,720,96));
    mvp[15]=-800.f;
    assert(!SmallProjectedSkin(mvp,720,120));
    mvp[15]=800.f;
    mvp[11]=0.f;
    assert(!SmallProjectedSkin(mvp,720,120));
    SkinRangeCache cache;
    AtomicMesh mesh,part;
    part.vertices.resize(256);
    part.indices={0,1,2};
    auto append=[&](unsigned id,unsigned rows,bool hit){
        if(!cache.Active())cache.Begin(mesh,id);
        auto base=cache.Vertices(mesh);
        const auto same=cache.Match(mesh,id,rows,part);
        assert(same==hit);
        if(!same){
            mesh.vertices.insert(mesh.vertices.end(),part.vertices.begin(),part.vertices.end());
            for(auto index:part.indices)mesh.indices.push_back(base+index);
        }
    };
    auto finish=[&](unsigned count){
        auto lease=cache.Finish(mesh);
        assert(mesh.indices.size()==count*3 && mesh.vertices.size()==count*256);
        assert(mesh.indices.back()==(count-1)*256+2);
        cache.Release(mesh,true);
        assert(mesh.indices.empty() && mesh.vertices.empty());
        return lease;
    };
    append(1,3,false);append(2,9,false);assert(!finish(2));
    append(1,3,true);append(2,9,true);auto first=finish(2);assert(first);
    append(1,3,true);append(2,9,true);assert(finish(2)==first);
    // Clipping can replace, shorten or extend a run; rebase its entire suffix.
    append(1,3,true);append(3,9,false);assert(!finish(2));
    append(1,3,true);assert(!finish(1));
    append(1,3,true);auto shorter=finish(1);assert(shorter && shorter!=first);
    append(1,6,false);append(2,9,false);assert(!finish(2));
    append(1,6,true);cache.Release(mesh,false);
    append(1,6,false);assert(!finish(1));
    // Even a full cache cannot pin entries from an old scene.
    for(unsigned i=2;i<1200;++i){append(i,3,false);assert(!finish(1));}
    append(1,6,false);assert(!finish(1));
    // A frame with many different actors must not evict the full run set.
    SkinRangeCache crowd;
    for(int frame=0;frame<2;++frame){
        for(unsigned i=1;i<=185;++i){
            crowd.Begin(mesh,i);
            const auto same=crowd.Match(mesh,i,3,part);
            assert(same==(frame!=0));
            if(!same){mesh.vertices=part.vertices;mesh.indices=part.indices;}
            assert(bool(crowd.Finish(mesh))==same);
            crowd.Release(mesh,true);
        }
    }
}
