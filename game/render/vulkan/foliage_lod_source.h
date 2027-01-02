#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace pal4::vulkan::foliage_detail {
using Vec=std::array<float,3>;
using Uv=std::array<float,2>;
using Color=std::array<std::uint8_t,4>;
inline Vec Sub(Vec a,Vec b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline float Dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec Cross(Vec a,Vec b){
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
inline bool Normalize(Vec& v,float& length){
    length=std::sqrt(Dot(v,v));
    if(!(length>1.e-5f && std::isfinite(length)))return false;
    for(auto& x:v)x/=length;
    return true;
}

struct Material {
    const void* texture{};
    const void* raster{};
    const std::uint8_t* pixels{};
    int width{},height{},stride{};
    std::uint32_t sampling{},geometryFlags{};
    Color tint{};
    Vec surface{};
    bool operator==(const Material&) const=default;
    bool Cutout(const std::array<int,4>& rect) const {
        bool hole=false,solid=false;
        for(int y=rect[1];y<rect[3];++y){
            const auto* row=pixels+std::size_t(y)*stride;
            for(int x=rect[0];x<rect[2];++x){
                const auto alpha=row[x*4+3];
                hole|=alpha==0;solid|=alpha>=128;
                if(hole && solid)return true;
            }
        }
        return false;
    }
};

// Snapshot the actual single BinMesh, not just the original triangle list:
// PAL4 cards commonly use 11-index strips with degenerate connectors.
struct Snapshot {
    const void *parent{},*frame{},*geometry{},*material{};
    Material state;
    std::array<Vec,4> ltm{};
    std::array<Vec,8> position{};
    std::array<Uv,8> uv{};
    std::array<Color,8> colors{};
    std::array<std::uint16_t,12> indices{};
    unsigned count{};
    bool strip{};
    bool operator==(const Snapshot&) const=default;

    template<class Atomic>
    bool Read(const Atomic& atomic){
        auto* g=atomic.geometry;
        auto* f=atomic.getFrame();
        if(!g || !f || !f->getParent() || g->numVertices!=8 || g->numTriangles!=4 ||
           g->numMorphTargets!=1 || !g->morphTargets || !g->morphTargets[0].vertices ||
           g->numTexCoordSets!=1 || !g->texCoords[0] || g->matList.numMaterials!=1 ||
           !g->meshHeader || g->meshHeader->numMeshes!=1 || g->meshHeader->flags>1)return false;
        const auto& mesh=g->meshHeader->getMeshes()[0];
        auto* mat=mesh.material;
        if(!mat || mat->pipeline || mat->color.alpha!=255 || !mat->texture || !mat->texture->raster ||
           !mesh.indices || mesh.numIndices<6 || mesh.numIndices>indices.size())return false;
        auto* tex=mat->texture;auto* r=tex->raster;
        if(!r->pixels || r->format!=std::remove_pointer_t<decltype(r)>::C8888 || r->depth!=32 ||
           r->width<=0 || r->width>4096 || r->height<=0 || r->height>4096 ||
           r->stride<r->width*4 || r->stride>65536)return false;
        const auto* matrix=f->getLTM();
        if(!matrix)return false;
        frame=f;parent=f->getParent();geometry=g;material=mat;
        const auto rgba=[](const auto& c)->Color{return {c.red,c.green,c.blue,c.alpha};};
        const auto vec=[](const auto& v)->Vec{return {v.x,v.y,v.z};};
        const auto& s=mat->surfaceProps;
        state={tex,r,r->pixels,r->width,r->height,r->stride,tex->filterAddressing,g->flags,
               rgba(mat->color),{s.ambient,s.specular,s.diffuse}};
        ltm={vec(matrix->right),vec(matrix->up),vec(matrix->at),vec(matrix->pos)};
        for(unsigned i=0;i<8;++i){
            position[i]=vec(g->morphTargets[0].vertices[i]);
            const auto& coord=g->texCoords[0][i];
            uv[i]={coord.u,coord.v};
            colors[i]=g->colors?rgba(g->colors[i]):Color{255,255,255,255};
        }
        count=mesh.numIndices;strip=g->meshHeader->flags==1;
        std::copy_n(mesh.indices,count,indices.begin());
        return true;
    }
};

struct Shape {
    Vec center{},u{},v{},normal{};
    float width{},height{};
    std::array<Uv,4> uv{};
    std::array<Color,4> colors{};
    // A cutout elsewhere on a shared atlas is not evidence about this
    // sheet. Only sample texel centers in this UV rectangle; reject wraps.
    bool TexelRect(const Material& state,std::array<int,4>& rect) const {
        for(int i=0;i<2;++i){
            const double size=i?state.height:state.width;
            if(!(uv[0][i]>=0 && uv[3][i]<=1))return false;
            rect[i]=int(std::ceil(uv[0][i]*size-.5));
            rect[i+2]=int(std::floor(uv[3][i]*size-.5))+1;
            if(rect[i]>=rect[i+2])return false;
        }
        return true;
    }
};

inline bool DoubleSided(const Snapshot& src,const std::array<unsigned,8>& corner){
    if(!src.strip && src.count!=12)return false;
    unsigned faces[16]{},triangles=0;
    for(unsigned i=2;i<src.count;i+=src.strip?1:3){
        auto a=src.indices[i-2],b=src.indices[i-1],c=src.indices[i];
        if(a>=8 || b>=8 || c>=8)return false;
        if(src.strip && (a==b || b==c || a==c))continue;
        if(src.strip && (i&1))std::swap(a,b);
        const auto x=corner[a],y=corner[b],z=corner[c];
        if(x==y || y==z || z==x)return false;
        const unsigned mask=(1u<<x)|(1u<<y)|(1u<<z);
        const bool reverse=(x>y)^(x>z)^(y>z);
        faces[mask]|=reverse?1u:2u;
        ++triangles;
    }
    // Two complementary halves along one diagonal, each with both windings.
    return triangles==4 && ((faces[7]==3 && faces[14]==3) || (faces[11]==3 && faces[13]==3));
}

inline bool Describe(const Snapshot& src,Shape& out){
    Uv lo=src.uv[0],hi=lo;
    for(const auto& uv:src.uv)for(int j=0;j<2;++j){
        if(!std::isfinite(uv[j]))return false;
        lo[j]=std::min(lo[j],uv[j]);hi[j]=std::max(hi[j],uv[j]);
    }
    if(!(hi[0]>lo[0] && hi[1]>lo[1]))return false;
    std::array<unsigned,8> corner{};
    std::array<Vec,4> local{},p{};
    unsigned seen[4]{};
    for(unsigned i=0;i<8;++i){
        const auto& uv=src.uv[i];
        if((uv[0]!=lo[0] && uv[0]!=hi[0]) || (uv[1]!=lo[1] && uv[1]!=hi[1]) ||
           src.colors[i][3]!=255)return false;
        const unsigned j=(uv[0]==hi[0]?1u:0u)+(uv[1]==hi[1]?2u:0u);
        corner[i]=j;
        if(seen[j] && (local[j]!=src.position[i] || out.colors[j]!=src.colors[i]))return false;
        ++seen[j];local[j]=src.position[i];out.colors[j]=src.colors[i];out.uv[j]=uv;
    }
    if(!DoubleSided(src,corner))return false;
    for(unsigned j=0;j<4;++j){
        if(seen[j]!=2)return false;
        for(int k=0;k<3;++k){
            double x=src.ltm[3][k];
            for(int a=0;a<3;++a)x+=double(src.ltm[a][k])*local[j][a];
            if(!(std::abs(x)<1.e7))return false;
            p[j][k]=static_cast<float>(x);
            out.center[k]+=p[j][k]*.25f;
        }
    }
    out.u=Sub(p[1],p[0]);out.v=Sub(p[2],p[0]);
    const auto warp=Sub(Sub(p[3],p[2]),out.u);
    if(!Normalize(out.u,out.width) || !Normalize(out.v,out.height) ||
       std::abs(Dot(out.u,out.v))>.12f)return false;
    const float tolerance=.005f*std::min(out.width,out.height);
    if(Dot(warp,warp)>tolerance*tolerance)return false;
    out.normal=Cross(out.u,out.v);float length;
    return Normalize(out.normal,length);
}

inline bool Crossed(const Shape& a,const Shape& b){
    const auto similar=[](float x,float y){return std::min(x,y)>=.9f*std::max(x,y);};
    const auto delta=Sub(a.center,b.center);
    const float tolerance=.04f*std::min({a.width,a.height,b.width,b.height});
    return a.uv==b.uv && a.colors==b.colors && Dot(delta,delta)<=tolerance*tolerance &&
        similar(a.width,b.width) && similar(a.height,b.height) &&
        std::abs(Dot(a.normal,b.normal))<=.15f &&
        (Dot(a.v,b.v)>=.995f || Dot(a.u,b.u)>=.995f);
}
}
