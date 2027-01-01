#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace pal4::mods::wardrobe::geometry {
using Bytes=std::vector<std::uint8_t>;
using View=std::span<const std::uint8_t>;
inline void valid(bool ok){if(!ok)throw std::runtime_error("Incompatible wardrobe geometry or skeleton");}
inline std::uint32_t word(View v,std::size_t k){
 valid(k<=v.size() && v.size()-k>=4);
 return unsigned(v[k])|(unsigned(v[k+1])<<8)|(unsigned(v[k+2])<<16)|(unsigned(v[k+3])<<24);
}
struct Chunk{
 std::size_t at{},size{};
 View bytes(View v)const{return v.subspan(at,size);}
};
inline Chunk next(View v,std::size_t& pos,std::size_t end){
 valid(end<=v.size() && pos<=end && end-pos>=12);
 const auto length=word(v,pos+4);
 valid(length<=end-pos-12);
 Chunk c{pos,12u+length};pos+=c.size;
 return c;
}
struct Layout{
 Chunk list;
 std::vector<Chunk> parts;
 explicit Layout(View v){
  valid(v.size()<=(32u<<20) && word(v,0)==16 && word(v,4)==v.size()-12);
  std::size_t pos=12;
  while(pos<v.size()){
   const auto c=next(v,pos,v.size());
   if(word(v,c.at)!=26)continue;
   valid(!list.size);list=c;
  }
  valid(list.size>0);
  pos=list.at+12;const auto end=list.at+list.size;
  const auto header=next(v,pos,end);valid(word(v,header.at)==1 && header.size==16);
  const auto count=word(v,header.at+12);valid(count>0 && count<=4096);
  while(pos<end){
   const auto c=next(v,pos,end);valid(word(v,c.at)==15 && parts.size()<count);
   parts.push_back(c);
  }
  valid(parts.size()==count);
 }
};
inline bool equal(View a,View b){return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin());}
// The complete FrameList, animation bindings, atomic-to-geometry mapping,
// clump extensions and all stream versions must match byte for byte.
// Only the authorized Geometry chunks are replaced. Never rewrite weights,
// bones, positions, skin indices, textures, keyframes or the original CPK.
inline Bytes combine(View base,View add,std::span<const unsigned> indices){
 Layout a(base),b(add);
 valid(!indices.empty() && a.parts.size()==b.parts.size() && a.list.at==b.list.at &&
       equal(base.first(4),add.first(4)) &&
       equal(base.subspan(8,a.list.at+4-8),add.subspan(8,b.list.at+4-8)) &&
       equal(base.subspan(a.list.at+8,20),add.subspan(b.list.at+8,20)) &&
       equal(base.subspan(a.list.at+a.list.size),add.subspan(b.list.at+b.list.size)));
 std::vector<bool> use(a.parts.size());
 std::size_t n=base.size();
 for(auto i:indices){
  valid(i<use.size() && !use[i]);use[i]=true;
  n=n-a.parts[i].size+b.parts[i].size;
  valid(n<=(32u<<20));
 }
 Bytes out;out.reserve(n);
 auto append=[&](View part){out.insert(out.end(),part.begin(),part.end());};
 append(base.first(a.parts.front().at));
 for(std::size_t i=0;i<use.size();++i)append(use[i]?b.parts[i].bytes(add):a.parts[i].bytes(base));
 append(base.subspan(a.list.at+a.list.size));valid(out.size()==n);
 auto set=[&](std::size_t k,std::size_t x){for(unsigned i=0;i<4;++i)out[k+i]=std::uint8_t(x>>(i*8));};
 set(4,n-12);set(a.list.at+4,n-(base.size()-a.list.size)-12);
 return out;
}
}
