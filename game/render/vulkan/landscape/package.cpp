#include "package.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace pal4::vulkan::landscape {
namespace {
constexpr std::uint64_t kMaxBytes=1024ull*1024*1024;
constexpr std::uint32_t kMaxVertices=6'000'000, kMaxIndices=18'000'000;
constexpr std::uint32_t kMaxDraws=1'000'000, kMaxTextures=128, kMaxViews=1024, kMaxDimension=2048;

class Reader {
    std::ifstream in_;
    std::uint64_t remaining_{};
public:
    explicit Reader(const std::filesystem::path& path):in_(path,std::ios::binary|std::ios::ate){
        if(!in_)throw std::runtime_error("landscape: cannot open package");
        const auto end=in_.tellg();
        if(end<0 || static_cast<std::uint64_t>(end)>kMaxBytes)
            throw std::runtime_error("landscape: invalid package size");
        remaining_=static_cast<std::uint64_t>(end);
        in_.seekg(0);
        if(!in_)throw std::runtime_error("landscape: cannot seek package");
    }
    void bytes(void* out,std::uint64_t count){
        if(count>remaining_ || count>static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()))
            throw std::runtime_error("landscape: truncated package");
        if(count && !in_.read(static_cast<char*>(out),static_cast<std::streamsize>(count)))
            throw std::runtime_error("landscape: failed to read package");
        remaining_-=count;
    }
    std::uint32_t u32(){
        unsigned char b[4];bytes(b,4);
        return std::uint32_t(b[0]) | (std::uint32_t(b[1])<<8) |
               (std::uint32_t(b[2])<<16) | (std::uint32_t(b[3])<<24);
    }
    float f32(){return std::bit_cast<float>(u32());}
    std::uint64_t remaining()const{return remaining_;}
};

void finite(float value){if(!std::isfinite(value))throw std::runtime_error("landscape: non-finite float");}
template<class Range> void floats(Reader& in,Range& values){for(auto& value:values){value=in.f32();finite(value);}}
void bound(std::uint32_t n,std::uint32_t max){if(!n || n>max)throw std::runtime_error("landscape: invalid count");}
}

Package LoadPackage(const std::filesystem::path& path){
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    Reader in(path);
    char magic[8];in.bytes(magic,sizeof(magic));
    const bool v2=std::memcmp(magic,"P4LAND02",8)==0;
    if(!v2 && std::memcmp(magic,"P4LAND01",8)!=0)throw std::runtime_error("landscape: invalid magic");
    const auto vertices=in.u32(),indices=in.u32(),draws=in.u32(),textures=in.u32(),views=in.u32();
    bound(vertices,kMaxVertices);bound(indices,kMaxIndices);bound(draws,kMaxDraws);
    bound(textures,kMaxTextures);bound(views,kMaxViews);
    if(indices%3)throw std::runtime_error("landscape: non-triangular index count");
    // u64 arithmetic and a remaining-bytes preflight prevent huge allocations
    // from tiny or truncated inputs. Each texture needs its width/height header.
    const auto fixed=std::uint64_t(views)*28+std::uint64_t(draws)*32+
                     std::uint64_t(vertices)*40+std::uint64_t(indices)*4+std::uint64_t(textures)*8;
    if(fixed+(v2?8:0)>in.remaining())throw std::runtime_error("landscape: truncated package arrays");
    Package out;
    if(v2){
        const std::array<std::uint32_t,2> detail{in.u32(),in.u32()};
        if(detail[0]>=textures||detail[1]>=textures)
            throw std::runtime_error("landscape: invalid detail texture");
        out.detail=detail;
    }
    out.views.resize(views);out.draws.resize(draws);out.vertices.resize(vertices);out.indices.resize(indices);
    for(auto& view:out.views){
        floats(in,view.eye);floats(in,view.forward);view.tanHalfFovX=in.f32();finite(view.tanHalfFovX);
        const double n=double(view.forward[0])*view.forward[0]+double(view.forward[1])*view.forward[1]+double(view.forward[2])*view.forward[2];
        if(n<1.e-12 || view.tanHalfFovX<=0 || view.tanHalfFovX>1000)
            throw std::runtime_error("landscape: invalid camera");
    }
    for(auto& draw:out.draws){
        draw.first=in.u32();draw.count=in.u32();draw.albedo=in.u32();draw.normal=in.u32();draw.kind=in.u32();
        draw.roughness=in.f32();draw.gain=in.f32();draw.variation=in.f32();
        finite(draw.roughness);finite(draw.gain);finite(draw.variation);
        if(!draw.count || draw.first%3 || draw.count%3 || draw.first>indices || draw.count>indices-draw.first ||
           draw.albedo>=textures || draw.normal>=textures || draw.kind>9)
            throw std::runtime_error("landscape: invalid draw");
    }
    // Keep validation on both paths without a separate stream call per float.
    if constexpr(std::endian::native==std::endian::little)
        in.bytes(out.vertices.data(),std::uint64_t(vertices)*sizeof(Vertex));
    for(auto& vertex:out.vertices){
        if constexpr(std::endian::native==std::endian::little){
            for(float v:vertex.position)finite(v);
            for(float v:vertex.normal)finite(v);
            for(float v:vertex.uv)finite(v);
        }else{
            floats(in,vertex.position);floats(in,vertex.normal);floats(in,vertex.uv);
            in.bytes(vertex.tint,4);in.bytes(vertex.light,4);
        }
        // Zero-length normals are deliberately permitted for legacy data.
    }
    if constexpr(std::endian::native==std::endian::little)
        in.bytes(out.indices.data(),std::uint64_t(indices)*sizeof(std::uint32_t));
    for(auto& index:out.indices){
        if constexpr(std::endian::native!=std::endian::little)index=in.u32();
        if(index>=vertices)throw std::runtime_error("landscape: invalid index");
    }
    out.textures.reserve(textures);
    for(std::uint32_t i=0;i<textures;++i){
        Texture texture;texture.width=in.u32();texture.height=in.u32();
        bound(texture.width,kMaxDimension);bound(texture.height,kMaxDimension);
        const std::uint64_t size=std::uint64_t(texture.width)*texture.height*4;
        if(size>in.remaining())throw std::runtime_error("landscape: truncated texture");
        texture.rgba.resize(static_cast<std::size_t>(size));in.bytes(texture.rgba.data(),size);
        out.textures.push_back(std::move(texture));
    }
    if(in.remaining())throw std::runtime_error("landscape: trailing data");
    return out;
}
}
