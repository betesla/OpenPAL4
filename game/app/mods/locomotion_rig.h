#pragma once
#include "app/mods/locomotion_plan.h"
#include "core/characters/actor_dff_source.h"
#include "core/effects/rw_binary.h"
#include <array>
#include <span>

namespace pal4::mods::locomotion {
// Read HAnim IDs from the same retained stream and in the same order as
// ReadDffAnimationHierarchy. Output matrices are mapped by that loader.
inline Rig bindRig(const Plan& p,const Setup& s,const portable::ActorDffSource& asset){
    namespace stream=portable::rw;
    stream::Input input(asset.bytes);
    const auto clump=input.ReadChunk(0,input.Size());
    require(clump.id==0x10);
    const auto root=input.Children(clump);
    const auto frames=input.Children(stream::First(root,0xe));
    const unsigned count=static_cast<unsigned>(asset.hierarchy.size());
    require(count>=11 && count<=capacity);
    std::array<int,capacity> ids{},stack{};
    Rig rig;rig.count=int(count);
    bool found=false;
    for(auto frame:frames)if(frame.id==3 && !found)
        for(auto ext:input.Children(frame)){
            if(ext.id!=0x11e || ext.end-ext.begin<20 || !input.U32(ext.begin+8))continue;
            require(input.U32(ext.begin+8)==count);
            stream::Range(ext.begin+20,count*12,ext.end);
            int depth=0,parent=-1;
            for(unsigned i=0;i<count;i++){
                const auto offset=ext.begin+20+i*12;
                ids[i]=static_cast<int>(input.U32(offset));
                const auto flags=input.U32(offset+8);
                require(flags<=3 && (!i || parent>=0));
                rig.parent[i]=parent;
                if(flags&2)stack[depth++]=parent;
                if(flags&1){require(depth || i+1==count);parent=depth?stack[--depth]:-1;}
                else parent=int(i);
            }
            found=true;break;
        }
    require(found);
    auto locate=[&](int id){
        int index=-1;
        for(int i=0;i<rig.count;++i)if(ids[i]==id){require(index<0);index=i;}
        require(index>=0);return index;
    };
    rig.pelvis=locate(p.pelvis);rig.spine=locate(p.spine);
    const auto waist=locate(p.waist);
    require(rig.below(waist,rig.pelvis) && rig.below(rig.spine,waist));
    bool alternate=rig.count==s.count;
    if(alternate)for(auto [i,id]:s.ids)alternate&=ids[i]==id;
    for(int k=0;k<2;++k){
        auto& leg=rig.legs[k];const auto& path=p.legs[k];
        leg={locate(path[0]),locate(path[1]),locate(path[2]),locate(path[3]),s.soles[k][0],s.soles[k][1]};
        require(rig.below(leg.thigh,waist) && !rig.below(leg.thigh,rig.spine) &&
                rig.parent[leg.calf]==leg.thigh && rig.parent[leg.foot]==leg.calf && rig.parent[leg.toe]==leg.foot);
        alternate&=s.feet[k]==leg.foot;
    }
    if(alternate){
        std::set<std::pair<int,int>> shapes;
        for(auto geom:input.Children(stream::First(root,0x1a)))if(geom.id==0xf){
            auto data=stream::First(input.Children(geom),1);stream::Range(data.begin,12,data.end);
            shapes.emplace(int(input.U32(data.begin+4)),int(input.U32(data.begin+8)));
        }
        alternate=s.matchesGeometry(shapes);
    }
    if(alternate){
        for(int i=0;i<2;++i){
            rig.legs[i].heelLocal=s.alternate[i][0];rig.legs[i].ballLocal=s.alternate[i][1];
        }
        rig.links=s.links;
    }
    return rig;
}
}
