#include "../../render/vulkan/alpha_footprint.h"
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using Proof=pal4::vulkan::AlphaFootprint;
using UV=Proof::UV;
void Check(bool result,const char* what){if(!result)throw std::runtime_error(what);}

struct Image {
    int width,height,stride;
    std::vector<std::uint8_t> data;
    Image(int w,int h):width(w),height(h),stride(w*4+11),data(std::size_t(stride)*h,0){
        for(int y=0;y<h;++y)for(int x=0;x<w;++x)Alpha(x,y)=255;
    }
    std::uint8_t& Alpha(int x,int y){return data[y*stride+4*x+3];}
    UV At(float x,float y)const{return {x/width,y/height};}
    void Build(Proof& fp,bool prefix=true,std::uint8_t minimum=255)const{
        Check(fp.Build(data.data(),width,height,stride,minimum,prefix),"could not build alpha proof");
    }
};
void Validation(){
    Proof fp;
    Image im(16,16);
    const auto a=im.At(2,2),b=im.At(12,2),c=im.At(2,12);
    Check(!fp.CoversTriangle(a,b,c),"empty proof");
    im.Build(fp);Check(fp.AllCovered(),"opaque RGB-black image");
    im.Alpha(4,4)=0;
    Check(fp.CoversTriangle(a,b,c),"borrowed mutable source");
    im.Build(fp);Check(!fp.CoversTriangle(a,b,c),"interior hole");
    im.Alpha(4,4)=129;im.Build(fp,true,130);
    Check(!fp.CoversTriangle(a,b,c),"threshold below");
    im.Build(fp,false,129);
    Check(fp.CoversTriangle(a,b,c),"threshold equality");
    Check(!fp.Build(nullptr,16,16,64) && !fp.Valid() && !fp.AllCovered(),"null reset");
    Check(!fp.Build(im.data.data(),16,16,63),"under-stride");
    Check(!fp.Build(im.data.data(),16,16,im.stride,0),"zero threshold");
    Check(!fp.Build(im.data.data(),16,16,std::numeric_limits<std::ptrdiff_t>::max()),"overflow");
    im.Build(fp);
    Check(!fp.CoversTriangle({std::numeric_limits<float>::quiet_NaN(),0},b,c,true),"nan");
    Check(!fp.CoversTriangle(a,b,{0,std::numeric_limits<float>::infinity()},true),"infinity");
    Check(!fp.CoversTriangle(a,b,{1.e27f,0},true),"huge coordinate");
    Check(!fp.CoversTriangle({0,0},a,b),"non-repeat edge");
}
void ShapeAndBatch(bool prefix){
    Proof fp;Image im(16,16);
    const auto a=im.At(2,2),b=im.At(12,2),c=im.At(2,12),bad=im.At(10.5f,10.5f);
    im.Alpha(10,10)=0;im.Build(fp,prefix);
    Check(fp.CoversTriangle(a,b,c) && fp.CoversTriangle(c,b,a),"rejected clear triangle inside dirty box");
    Check(!fp.CoversTriangle(b,c,bad),"dirty second half");
    Check(fp.CoversTriangle(b,c,b) && fp.CoversTriangle(a,a,a),"clear UV segment or point");
    Check(!fp.CoversTriangle(bad,bad,bad),"bad UV point");
    Check(!fp.CoversTriangle(a,bad,bad),"bad UV line");
    const auto fringe=im.At(9.375f,10.5f);
    Check(!fp.CoversTriangle(fringe,fringe,fringe),"quarter texel margin");
    struct Vertex {UV uv,lightUv;};
    struct Batch {unsigned firstIndex,indexCount;};
    struct Mesh {std::vector<Vertex> vertices;std::vector<unsigned> indices;};
    Mesh mesh{{{bad,a},{bad,b},{bad,c},{bad,bad}},{3,3,3,0,1,2,0,2,3}};
    Check(fp.Covers(mesh,Batch{3,3}),"wrong firstIndex or UV2");
    Check(!fp.Covers(mesh,Batch{3,3},false),"base channel ignored");
    Check(!fp.Covers(mesh,Batch{3,6}),"batch with second hole");
    Check(!fp.Covers(mesh,Batch{3,4}) && !fp.Covers(mesh,Batch{3,0}),"invalid count");
    Check(!fp.Covers(mesh,Batch{~0u,3}) && !fp.Covers(mesh,Batch{3,~0u}),"invalid index range");
    mesh.indices[4]=1000;
    Check(!fp.Covers(mesh,Batch{3,3}),"unbound vertex");
    im.Alpha(7,7)=0;im.Build(fp,prefix);
    Check(!fp.CoversTriangle(a,b,c),"diagonal contact");
}
void RepeatAndWords(bool prefix){
    Proof fp;Image im(193,8);
    const auto a=im.At(2,3),b=im.At(190,3),c=im.At(2,4);
    for(int x:{2,63,64,80,127,128,189}){
        im.Alpha(x,3)=0;im.Build(fp,prefix);
        Check(!fp.CoversTriangle(a,b,c),"missed first, middle or last word");
        im.Alpha(x,3)=255;
    }
    im.Alpha(192,3)=0;im.Build(fp,prefix);
    Check(fp.CoversTriangle(a,b,c),"word mask spilled beyond right edge");
    for(float x:{0.f,-193.f,193.f}){
        const auto pt=im.At(x,3);
        Check(!fp.CoversTriangle(pt,pt,pt,true),"horizontal repeat seam");
    }
    const auto left=im.At(-190,3);
    Check(fp.CoversTriangle(left,left,left,true),"negative repeat");
    Check(!fp.CoversTriangle(left,left,left,false),"repeat without permission");
    im.Alpha(192,3)=255;im.Alpha(2,7)=0;im.Build(fp,prefix);
    const auto y=im.At(2,0);
    Check(!fp.CoversTriangle(y,y,y,true),"vertical repeat seam");
    Check(!fp.CoversTriangle(im.At(-5000,2),b,c,true),"pathological repeat span");
}

// Independent separating-axis oracle: test a bad texel's expanded square
// against all triangle edge normals and the two box axes, without scanning rows.
bool Touches(const std::array<UV,3>& p,double cx,double cy){
    const auto separates=[&](double x,double y){
        double lo=1.e20,hi=-1.e20;
        for(auto v:p){
            const auto d=(v[0]-cx)*x+(v[1]-cy)*y;
            lo=std::min(lo,d);hi=std::max(hi,d);
        }
        const auto radius=(1.25+1./1048576.)*(std::abs(x)+std::abs(y));
        return lo>radius || hi< -radius;
    };
    if(separates(1,0) || separates(0,1))return false;
    for(int i=0;i<3;++i){
        auto a=p[i],b=p[(i+1)%3];
        if(separates(b[1]-a[1],a[0]-b[0]))return false;
    }
    return true;
}
void Oracle(bool prefix){
    Proof fp;Image im(16,16);
    constexpr std::array<std::pair<int,int>,3> holes{{{3,2},{13,12},{0,15}}};
    for(auto [x,y]:holes)im.Alpha(x,y)=0;
    im.Build(fp,prefix);
    std::uint32_t seed=941u;
    const auto point=[&](){
        seed=seed*1664525u+1013904223u;
        return float((seed>>8)%384u)/16.f-4.f;
    };
    unsigned checked=0;
    for(unsigned i=0;i<1500;++i){
        std::array<UV,3> p{};
        for(auto& v:p)v={point(),point()};
        bool hit=false;
        for(auto [x,y]:holes)for(int dx=-16;dx<=16;dx+=16)for(int dy=-16;dy<=16;dy+=16)
            hit|=Touches(p,x+dx+.5,y+dy+.5);
        const auto get=[&](std::size_t n){return im.At(p[n][0],p[n][1]);};
        const bool ok=fp.CoversIndexed(std::array<int,3>{0,1,2},3,get,true);
        Check(ok!=hit,"row proof disagrees with separating-axis oracle");
        checked+=ok;
    }
    Check(checked>0 && checked<1500,"insufficient oracle coverage");
}
} // namespace
int main(){
    try{
        Validation();
        for(bool prefix:{false,true}){ShapeAndBatch(prefix);RepeatAndWords(prefix);Oracle(prefix);}
        std::cout<<"alpha footprint checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
