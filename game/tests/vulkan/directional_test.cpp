#include "render/vulkan/mods/directional_shader.h"
#include "render/vulkan/directional_frame.h"
#include "render/vulkan/dynamic_receiver.h"
#include "render/vulkan/atomic_mesh.h"
#include "render/skin_material.h"
#include "render/skin_mip.h"
#include "render/vulkan/skin_surface.h"
#include <iostream>
#include <limits>
#include <source_location>
#include <string>
#include <string_view>
#include <stdexcept>

namespace {
void check(bool good,std::source_location where=std::source_location::current()){
    if(!good)throw std::runtime_error("directional test failed at "+std::string(where.file_name())+":"+std::to_string(where.line()));
}
struct Report final:pal4::vulkan::DirectionalReadback {
    unsigned seen{};
    void complete()noexcept override{++seen;}
};
void inspect(bool ray,bool audit,bool bounce=false,bool local=false){
    auto program=local?pal4::vkmods::CompilePoints(ray,audit):pal4::vkmods::CompileDirectional(ray,audit,bounce);
    check(program.vertex.size()>5 && program.fragment.size()>5);
    unsigned init=0,proceed=0,test=0,add=0,bitOr=0,custom=0,primitive=0,barycentric=0,distance=0;
    bool rangeOffset=false,binOffset=false;
    const auto& words=program.fragment;
    for(std::size_t i=5;i<words.size();){
        const auto n=words[i]>>16;check(n && n<=words.size()-i);
        switch(words[i]&0xffffu){
            case 72: // OpMemberDecorate ... Offset
                if(n==5 && words[i+3]==35){
                    rangeOffset|=words[i+4]==800;
                    binOffset|=words[i+4]==2848;
                }
                break;
            case 4473:++init;break; // OpRayQueryInitializeKHR
            case 4477:++proceed;break;
            case 4479:++test;break;
            case 6024:++barycentric;break;
            case 6018:++distance;break;
            case 6023:++primitive;break; // OpRayQueryGetIntersectionPrimitiveIndexKHR
            case 6019:++custom;break; // OpRayQueryGetIntersectionInstanceCustomIndexKHR
            case 234:++add;break;  // OpAtomicIAdd
            case 241:++bitOr;break; // OpAtomicOr on query counter overflow
        }
        i+=n;
    }
    // Both lights publish per-hull exact raster hits and per-instance query
    // hits. Only the query histogram has an overflow flag. Neither should
    // add buffer traffic to non-audited shader variants.
    const unsigned directAdds = audit ? (ray ? 8u : 6u) : 0u;
    check(bool(bitOr)==(ray&&audit));
    check(rangeOffset==(ray&&audit) && binOffset==(ray&&audit));
    if(local){
        check(init==unsigned(ray) && proceed==unsigned(ray) && test==unsigned(ray));
        check(primitive==unsigned(ray&&audit) && !barycentric && !distance && custom==unsigned(ray&&audit));
        check(add==directAdds);
        return;
    }
    if(bounce){
        if(ray){
            check(init>=3 && proceed>=3 && test>=3 && primitive && custom && barycentric && distance);
            if(audit)check(primitive>=3 && custom>=3);
            check(audit?add>=11:add==0);
        }else {
            check(!(init || proceed || test || primitive || custom || barycentric || distance));
            check(audit?add>=2:add==0);
        }
        return;
    }
    check(primitive==custom && custom==unsigned(ray && audit));
    check(init==unsigned(ray) && proceed==unsigned(ray) && test==unsigned(ray));
    check(add==directAdds);
}
}
int main(int argc,char** argv)try{
    check(argc==1 || (argc==2 && std::string_view(argv[1])=="--raster-only"));
    using namespace pal4;
    {
        // Synthetic 2x2 plus 1x1 authored BGRA mip chain.
        std::array<std::byte,148> dds{};
        auto word=[&](unsigned at,unsigned value){
            for(unsigned i=0;i<4;++i)dds[at+i]=std::byte((value>>(8*i))&255u);
        };
        word(0,0x20534444);word(4,124);word(12,2);word(16,2);word(20,8);word(28,2);
        word(76,32);word(80,65);word(88,32);word(92,0xff0000);word(96,0xff00);
        word(100,0xff);word(104,0xff000000);
        check(portable::skin::selectMip(dds,1).pixels.data()==dds.data()+144);
        check(portable::skin::selectMip(dds,2).pixels.size()==16);
        check(!portable::skin::selectMip(std::span(dds).first(147),1).width);
        word(28,32);check(!portable::skin::selectMip(dds,1).width);
        vulkan::AtomicMesh posed;
        posed.vertices.resize(3);posed.indices={0,1,2};posed.batches.resize(1);
        posed.batches[0].indexCount=3;
        posed.vertices[1].position={1,0,0};posed.vertices[2].position={0,1,0};
        check(vulkan::surface::prepare(posed) && posed.vertices[2].environmentColor[2]==1);
        posed.vertices[2].position={0,0,1};
        check(vulkan::surface::prepare(posed) && posed.vertices[0].environmentColor[1]==-1);
        posed.batches[0].indexCount=6;check(!vulkan::surface::prepare(posed));
        auto shader=vkmods::CompileSkin();
        check(shader.vertex.size()>5 && shader.fragment.size()>5);
        portable::skin::Material surface;
        check(!surface.valid());
        // Validation only, never dereference the opaque map sentinel.
        int token=0;
        surface.map=reinterpret_cast<rw::Texture*>(&token);
        check(surface.valid());
        surface.roughness=-1;check(!surface.valid());surface.roughness=.45f;
        surface.kind=portable::skin::Material::eye;
        surface.iris=surface.pupil;check(!surface.valid());surface.iris=.35f;
        surface.depth=std::numeric_limits<float>::quiet_NaN();check(!surface.valid());
    }
    portable::DirectionalLight light;
    check(!light.enabled() && light.valid());light.mode=portable::DirectionalLight::Mode::query;
    check(light.enabled() && light.valid());
    check(!light.bounceEnabled());
    light.reflection=.5f;check(light.bounceEnabled() && light.valid());
    light.roughness=2;check(!light.valid());light.roughness=0;
    light.reflection=0;light.indirect=.1f;check(light.bounceEnabled() && light.valid());
    light.sky[1]=std::numeric_limits<float>::infinity();check(!light.valid());light.sky[1]=1;
    light.dynamicTriangles=65536;check(light.valid());
    light.dynamicTriangles=65537;check(!light.valid());light.dynamicTriangles=0;
    light.toLight={};check(!light.valid());light.toLight={0,1,0};
    light.bias=std::numeric_limits<float>::quiet_NaN();check(!light.valid());
    vulkan::DirectionalFrame frame;
    {
        namespace rec=vulkan::receivers;
        auto& ctx=rec::current;
        ctx.start(&frame,frame,nullptr);check(!ctx.host);
        vulkan::DirectionalFrame lamps;
        lamps.light.dynamicTriangles=101;
        ctx.start(&frame,frame,&lamps);
        check(ctx.host==&frame && !ctx.sun.budgets[0].fits(3,3,1));
        auto& actor=ctx.points.budgets[1];
        auto& prop=ctx.points.budgets[0];
        check(actor.fits(153,100,1) && !actor.fits(156,100,1));
        check(!prop.fits(153,100,1) && !prop.fits(3,102,1));
        prop.take(150,100,1);check(!prop.fits(3,1,1) && actor.fits(153,100,1));
        {rec::Draw scope(2,true);check(ctx.mask==2 && ctx.kind==1.f);}
        check(!ctx.mask && !ctx.kind);
        rec::Envelope box;
        box.add({1,1,1});box.add({11,31,9});
        // The exact fallback publishes only entire opaque meshes, and rejects
        // partial budgets, invalid indices and alpha materials atomically.
        rec::Hulls exact;
        vulkan::AtomicMesh small;
        small.vertices.resize(3);
        for(auto& v:small.vertices)v.color[3]=1.f;
        small.vertices[0].position={2,2,2};small.vertices[1].position={3,2,2};small.vertices[2].position={2,3,2};
        small.indices={0,1,2};
        vulkan::AtomicBatch batch;batch.indexCount=3;batch.color[3]=1.f;
        small.batches.push_back(batch);
        check(exact.add(box,false) && exact.exact(0,small));
        check(exact.triangleCount==1 && exact.exactRanges[0][0]==0 && exact.exactRanges[0][1]==1 &&
              exact.exactVertices[1][0]==3.f);
        check(exact.add(box,false));small.indices[2]=99;
        check(!exact.exact(1,small) && exact.triangleCount==1 && !exact.exactRanges[1][1]);
        small.indices[2]=2;small.batches[0].alphaCutoff=0.f;
        check(!exact.exact(1,small) && exact.triangleCount==1);
        check(exact.add(box,true));
        small.batches[0].alphaCutoff=.25f;
        check(!exact.exact(2,small));
        small.batches[0].alphaCutoff=0.f;
        small.batches[0].texture=reinterpret_cast<rw::Texture*>(&small);
        check(!exact.exact(2,small) && exact.triangleCount==1);
        small.batches[0].texture=nullptr;
        small.batches[0].blend=1;
        check(!exact.exact(2,small));
        small.batches[0].blend=-1;
        small.vertices[2].color[3]=.99f;
        check(!exact.exact(2,small));
        small.vertices[2].color[3]=1.f;
        check(exact.exact(2,small) && exact.triangleCount==2);
        small.batches[0].alphaCutoff=-1.f;exact.triangleCount=128;
        check(!exact.exact(1,small) && !exact.exactRanges[1][1]);
        auto& h=ctx.points.hulls;
        check(h.add(box,false) && h.values[0].center[1]==16 && h.values[0].inverse[2]==.25f);
        check(h.add(box,false) && h.add(box,false) && !h.add(box,false));
        for(unsigned i=0;i<5;++i)check(h.add(box,true));
        check(!h.add(box,true));
        rec::Envelope late;late.add({20,20,20});late.add({40,40,40});
        small.batches[0].alphaCutoff=0.f;
        check(h.offer(late,true,small,false)==-1 && !h.triangleCount);
        small.indices[2]=99;
        check(h.offer(late,true,small,true)==-1 && !h.triangleCount && h.values[7].center[1]==16);
        small.indices[2]=2;
        check(h.offer(late,true,small,true)==7 && h.values[7].center[1]==30);
        check(h.offer(box,true,small,true)==6 && h.values[7].center[1]==30);
        small.batches[0].alphaCutoff=-1.f;
        check(h.offer(box,false,small,true)==2 && h.count==8 && h.objectCount==3 && h.triangleCount==3);
        check(h.exactRanges[7][0]==0 && h.exactRanges[6][0]==1 && h.exactRanges[2][0]==2);
        check(h.offer(box,false,small,true)==1 && h.offer(box,false,small,true)==0);
        check(h.offer(box,false,small,true)==-1 && h.triangleCount==5);
        h.triangleCount=128;
        check(h.offer(box,true,small,true)==-1 && !h.exactRanges[5][1]);
        ctx.start(&frame,frame,&lamps);
        box.add({900,1,1});
        check(!h.count && !h.add(box,true) && prop.fits(150,100,1));
        // Raster bounce must receive the same dynamic occluder hulls as the
        // direct pass, without double-publishing an aliased report.
        vulkan::DirectionalFrame bounceFrame;
        auto direct=std::make_shared<Report>(),bounce=std::make_shared<Report>();
        bounceFrame.report=direct;bounceFrame.bounce=bounce;
        rec::Group group;group.hulls.count=2;
        group.publish=[](vulkan::DirectionalReadback& target,const rec::Hulls& hulls,const std::array<rec::AuditItem,8>*)noexcept{
            static_cast<Report&>(target).seen+=hulls.count;
        };
        group.commit(bounceFrame);check(direct->seen==2 && bounce->seen==2);
        bounceFrame.bounce=direct;group.commit(bounceFrame);check(direct->seen==4);
        // No per-frame identity cache unless a requested audited capture is active.
        rec::Group instrumented;
        instrumented.start(100,false);check(!instrumented.audit);
        instrumented.start(100,true);check(bool(instrumented.audit));
        (*instrumented.audit)[0].asset=42;
        instrumented.start(100,false);check(!instrumented.audit);
        vulkan::auditFrameKey={7,99};
        lamps.light.audit=true;ctx.start(&frame,frame,&lamps);
        check(ctx.points.audit && !ctx.sun.audit);
        vulkan::auditFrameKey={};
        ctx.start(&frame,frame,&lamps);check(!ctx.points.audit);
        ctx.clear(&lamps);check(ctx.host==&frame);
        ctx.clear(&frame);check(!ctx.host);
    }
    auto report=std::make_shared<Report>();
    frame.report=report;frame.retire();check(!report->seen);
    frame.report=report;frame.submitted=true;frame.retire();frame.retire();check(report->seen==1);
    frame.bounce=report;frame.submitted=true;frame.retire();check(report->seen==2);
    inspect(false,false,true);inspect(false,true,true);
    inspect(false,false,false,true);inspect(false,true,false,true);
    if(argc==1){inspect(true,false,false,true);inspect(true,true,false,true);}
    if(argc==1){inspect(true,false,true);inspect(true,true,true);}
    inspect(false,false);inspect(false,true);
    if(argc==1){inspect(true,false);inspect(true,true);}
    std::cout<<"PASS directional frame ownership and SPIR-V "<<(argc==1?"query+raster":"raster only")<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
