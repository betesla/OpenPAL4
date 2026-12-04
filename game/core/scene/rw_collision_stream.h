#pragma once
#include "../effects/rw_binary.h"
#include "core/scene/rw_collision_compat.h"
namespace pal4::portable::rw {
inline rw_collision::Tree ReadCollisionTree(const Input& in,Chunk plugin,std::size_t triangle_count){
    Range(plugin.begin,4,plugin.end);
    // Original 0x7A8240 current-stream layout. Legacy pre-3.6 conversion is
    // deliberately not guessed; current PAL4 Q01 streams identify 3.7.0.2.
    Need(in.U32(plugin.begin)==0x37002,"unsupported RenderWare collision tree version");
    const auto tree=in.ReadChunk(plugin.begin+4,plugin.end);
    Need(tree.id==0x2c && tree.end==plugin.end,"invalid RenderWare collision tree chunk");
    const auto chunks=in.Children(tree);Need(chunks.size()==1 && chunks[0].id==1,"invalid RenderWare collision tree structure");
    const auto s=chunks[0];Range(s.begin,36,s.end);
    const auto flags=in.U32(s.begin),entries=in.U32(s.begin+28),splits=in.U32(s.begin+32);
    Need((flags&~1u)==0 && entries<=65535 && splits<=65535 && entries==triangle_count,"invalid RenderWare collision tree counts");
    Need(s.end-s.begin==36+std::size_t(splits)*16+((flags&1)?std::size_t(entries)*2:0),"invalid RenderWare collision tree size");
    rw_collision::Tree result;result.stream_flags=flags;result.entry_count=static_cast<std::uint16_t>(entries);
    for(unsigned i=0;i<3;++i){result.minimum[i]=static_cast<float>(in.Float(s.begin+4+i*4));result.maximum[i]=static_cast<float>(in.Float(s.begin+16+i*4));Need(result.minimum[i]<=result.maximum[i],"invalid RenderWare collision tree bounds");}
    auto p=s.begin+36;
    auto sector=[&](std::size_t at){return rw_collision::Sector{in.U8(at),in.U8(at+1),in.U16(at+2),static_cast<float>(in.Float(at+4))};};
    result.splits.reserve(splits);for(unsigned i=0;i<splits;++i){result.splits.push_back({sector(p),sector(p+8)});p+=16;}
    if(flags&1){result.entry_map.reserve(entries);for(unsigned i=0;i<entries;++i){const auto value=in.U16(p);Need(value<triangle_count,"invalid RenderWare collision entry map");result.entry_map.push_back(value);p+=2;}}
    rw_collision::ValidateTree(result);
    return result;
}
}
