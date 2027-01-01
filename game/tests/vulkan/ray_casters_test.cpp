#include "render/vulkan/query_audit.h"
#include "ray_casters.h"
#include <iostream>
#include <limits>
#include <string_view>
#include <vector>
using namespace pal4::vulkan;
namespace {
void check(bool result){if(!result)throw std::runtime_error("dynamic caster contract");}
auto opaque=[](const auto&...){return true;};
AtomicMesh make(){
    AtomicMesh mesh;
    mesh.objectToWorld={0,1,0,0,-1,0,0,0,0,0,1,0,10,20,30,1};
    for(std::array<float,3> p:std::array<std::array<float,3>,3>{{{0,0,0},{1,0,0},{0,1,0}}}){
        AtomicVertex v{};v.position=p;v.color[3]=1;
        v.lightUv[0]=std::bit_cast<float>(std::uint32_t(1u<<16));
        v.environmentColor={.25f,.75f,0,0};mesh.vertices.push_back(v);
    }
    mesh.indices={1,2,0};
    AtomicBatch b{};b.indexCount=3;b.color[3]=1;mesh.batches.push_back(b);
    return mesh;
}
}
int main()try{
    using namespace queryaudit;
    {
        begin(false);check(!capture);
        auto quad=make();
        quad.indices.insert(quad.indices.end(),{0,1,2});
        quad.batches.front().indexCount=6;
        ray::CastList inputs;inputs.start(2);
        auto owner=std::make_unique<Collection>();auto& c=*owner;
        std::array<std::uint8_t,1> bytes{5};
        auto gather=[&](const AtomicMesh& model,bool skin,auto filter){
            const auto& out=skin?inputs.actors:inputs.objects;
            const auto start=out.size();
            ray::gather(inputs,model,skin,{},filter);
            c.append(&inputs,skin,start,out.size(),bytes,skin?1:2);
        };
        auto bad=quad; bad.indices.back()=5000;
        gather(bad,false,opaque); // rollback one whole batch, no phantom range
        check(inputs.objects.empty() && c.objects.count==0);
        gather(quad,false,opaque);
        unsigned tests{};
        gather(quad,true,[&](const auto&...){return ++tests==2;});
        auto points=inputs.finish();
        c.finish(&inputs,points,inputs.actorCount,inputs.objectCount,inputs.masked,inputs.dropped);
        check(!c.map.fault && c.map.count==2 && c.map.masked==1 && c.map.dropped==3);
        check(c.map.item[0].atomic==1 && c.map.item[0].first==0 && c.map.item[0].count==1);
        check(c.map.item[1].atomic==2 && c.map.item[1].first==1 && c.map.item[1].count==1);
        check(c.map.item[1].low==Vec{9,20,30} && c.map.item[1].high==Vec{10,21,30});
        check(upload(c.map).ranges[1]==5u);
        auto over=std::make_unique<Collection>();
        std::vector<Vec> more((limit+1)*3);
        for(unsigned i=0;i<=limit;++i)over->append(&inputs,false,3*i,3*i+3,bytes,i);
        auto truncated=std::make_unique<Collection>(*over);
        over->finish(&inputs,more,0,limit+1,0,0);
        check(over->map.fault && std::string_view(over->map.fault)=="range-limit" && upload(over->map).count==0);
        truncated->finish(&inputs,std::span(more).first(limit*3),0,limit,0,1);
        check(!truncated->map.fault && truncated->map.count==limit && complete(truncated->map));
        auto gpu=upload(truncated->map);
        check(gpu.ranges.back()==limit*2+1 && gpu.count==limit);
        for(Word lane=0;lane<4;++lane){
            gpu.bins[lane*width+limit-1]=1;
            gpu.bins[lane*width+staticBin]=2;
            gpu.bins[lane*width+unknownBin]=3;
        }
        constexpr std::array<Word,4> total{6,6,6,6};
        check(!verify(truncated->map,gpu,total));
        gpu.bins.back()++;check(verify(truncated->map,gpu,total));gpu.bins.back()--;
        gpu.ranges[11]^=1;check(verify(truncated->map,gpu,total));gpu.ranges[11]^=1;
        gpu.overflow=1;check(verify(truncated->map,gpu,total));
        auto unknown=std::make_unique<Collection>();
        unknown->append(&inputs,true,0,3,{},0);
        unknown->finish(&inputs,points.first(3),1,0,0,0);
        gpu=upload(unknown->map);check(!unknown->map.fault && gpu.ranges[0]==2);
        gpu.bins[0]=1;
        check(verify(unknown->map,gpu,{1,0,0,0}));
        gpu.bins[0]=0;gpu.bins[unknownBin]=1;
        check(!verify(unknown->map,gpu,{1,0,0,0}));
        auto mismatch=std::make_unique<Collection>();
        mismatch->append(&inputs,true,3,6,bytes,1);check(mismatch->map.fault!=nullptr);
        auto budget=std::make_unique<Collection>();budget->hashRemaining=0;
        budget->append(&inputs,false,0,3,bytes,0);check(budget->map.fault!=nullptr);

        // Many draws of an immutable asset share only the hash, never a bin.
        auto batch=std::make_unique<Collection>();
        auto identity=std::make_shared<int>(1);
        batch->hashRemaining=bytes.size();
        for(Word i=0;i<439;++i)batch->appendOwned(&inputs,true,i*3,i*3+3,bytes,i%12,identity);
        for(Word i=0;i<12;++i)batch->appendOwned(&inputs,false,i*3,i*3+3,bytes,i,identity);
        batch->finish(&inputs,std::span(more).first(451*3),439,12,0,0);
        check(!batch->map.fault && batch->hashRemaining==0 && batch->cached==1);
        check(batch->map.count==451 && batch->map.item[439].first==439 && batch->map.item[450].atomic==11);
        check(batch->map.item[0].asset==batch->map.item[12].asset);
        check(upload(batch->map).ranges[450]==903);
        auto stale=std::make_unique<Collection>();stale->hashRemaining=bytes.size();
        stale->appendOwned(&inputs,true,0,3,bytes,0,identity);
        identity.reset();
        stale->appendOwned(&inputs,true,3,6,bytes,1,std::make_shared<int>(1));
        check(stale->map.fault && std::string_view(stale->map.fault)=="hash-budget");
        // Cross-group quota and maximal end cannot silently wrap or partially certify.
        auto split=std::make_unique<Collection>();
        split->append(&inputs,true,0,3,bytes,0);
        for(Word i=0;i<limit;++i)split->append(&inputs,false,i*3,i*3+3,bytes,i);
        split->finish(&inputs,more,1,limit,0,0);
        check(split->map.fault && upload(split->map).count==0);
        auto& m=unknown->map;
        m.item[0].count=m.actors=65536;
        check(upload(m).ranges[0]==131072);
        m.actors=65535;m.objects=1;
        check(!complete(m) && !upload(m).count);
    }
    auto mesh=make();
    SkinRows palette{{1,0,0,0},{0,1,0,0},{0,0,1,0},{1,0,0,4},{0,1,0,0},{0,0,1,0}};
    ray::CastList list;
    list.start(2,true);
    ray::gather(list,mesh,false,{},opaque);
    ray::gather(list,mesh,true,palette,opaque);
    auto v=list.finish();
    check(list.actorHits.size()==2 && list.actorHits[0][0]!=0);
    std::array<std::uint8_t,8> rgba{255,0,0,255,0,255,0,255};
    ray::Texels pixels{rgba.data(),2,1,8,true,false};
    check(pixels.sample(-.25f,0)==ray::Position{0,1,0});
    check(pixels.sample(1.2f,0)==ray::Position{1,0,0});
    std::array<ray::SurfaceCorner,3> corners{};
    for(auto& c:corners)c.color={1,1,1};
    float tint[]{.5f,1,1};
    auto record=ray::describe(v.data(),corners,pixels,tint);
    check(record[0]!=0 && record[1]==128 && record[2]==128 && record[3]==128);
    check(v.size()==6 && list.actorCount==1 && list.objectCount==1);
    check(v[0]==ray::Position{10,24,30} && v[3]==ray::Position{10,21,30});
    const auto hash=ray::CastList::fingerprint(v);
    palette[3][3]=8;
    list.start(2);ray::gather(list,mesh,true,palette,opaque);ray::gather(list,mesh,false,{},opaque);
    auto moved=list.finish();check(moved[0][1]==27 && hash!=ray::CastList::fingerprint(moved));
    list.start(1);ray::gather(list,mesh,false,{},opaque);ray::gather(list,mesh,true,palette,opaque);
    check(list.finish().size()==3 && list.dropped==1 && !list.objectCount);
    list.start(3);ray::gather(list,mesh,true,{},[](auto&...){return false;});
    check(list.finish().empty() && list.masked==1);
    list.start(3);ray::gather(list,mesh,true,{},opaque);
    check(list.finish()[0]==ray::Position{10,21,30}); // CPU skin path: no second pose
    mesh.indices[2]=100;
    list.start(3);ray::gather(list,mesh,true,palette,opaque);check(list.finish().empty() && list.dropped==1);
    mesh.indices[2]=0;palette.resize(3);
    list.start(3);ray::gather(list,mesh,true,palette,opaque);check(list.finish().empty());
    mesh.objectToWorld[5]=std::numeric_limits<float>::infinity();
    list.start(3);ray::gather(list,mesh,false,{},opaque);check(list.finish().empty());
    list.start(0);ray::gather(list,make(),true,{},opaque);check(list.finish().empty());
    std::cout<<"PASS dynamic world pose, CPU/palette skin, priority, transparency and reset\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
