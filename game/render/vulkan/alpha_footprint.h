#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace pal4::vulkan {

// Staging-only proof for indexed TRIANGLE_LIST draws using base-level RGBA8.
// Build once per (raster, pixel revision, threshold), not once per material.
// No borrowed pixels, UVs or native handles. A true result concerns this
// sampler only. It does not by itself establish the final fragment alpha.
//
// Contract: nearest or bilinear, no mips/aniso, actual post-transform UVs,
// no sample outside the convex UV triangle by more than 1/4 texel per axis.
// In particular, exclude extrapolated MSAA, arbitrary shader UV math and
// changing texture/vertex bindings. Fall back if the contract is not known.
// wrap=true requires REPEAT in BOTH axes; false requires the entire support
// to be inside the image, even with CLAMP or BORDER.
class AlphaFootprint final {
public:
    using UV=std::array<float,2>;

    // A set bit denotes a texel BELOW minAlpha. Each optional prefix counts
    // nonempty words, not texels. For a 1024x1024 map this is 128 + 34 KiB.
    bool Build(const std::uint8_t* rgba,int width,int height,std::ptrdiff_t stride,
               std::uint8_t minAlpha=255,bool prefix=true) {
        width_=height_=0;
        bad_.clear();prefix_.clear();
        if(!rgba || minAlpha==0 || width<=0 || height<=0 || width>8192 || height>8192 ||
           stride<width*4 || stride>std::numeric_limits<std::ptrdiff_t>::max()/height)return false;
        words_=(width+63)/64;
        bad_.resize(std::size_t(words_)*height);
        bool any=false;
        for(int y=0;y<height;++y){
            const auto* row=rgba+std::ptrdiff_t(y)*stride;
            auto* bits=bad_.data()+y*words_;
            for(int x=0;x<width;++x){
                if(row[x*4+3]<minAlpha){
                    bits[x>>6]|=Word{1}<<(x&63);
                    any=true;
                }
            }
        }
        if(!any)bad_.clear();
        else if(prefix){
            prefix_.resize(std::size_t(words_+1)*height);
            for(int y=0;y<height;++y){
                auto* sum=prefix_.data()+y*(words_+1);
                const auto* bits=bad_.data()+y*words_;
                for(int i=0;i<words_;++i)
                    sum[i+1]=static_cast<std::uint16_t>(sum[i]+(bits[i]!=0));
            }
        }
        width_=width;height_=height;uniform_=!any;
        return true;
    }

    bool Valid() const noexcept {return width_>0 && (uniform_ || bad_.size()==std::size_t(words_)*height_);}
    bool AllCovered() const noexcept {return Valid() && bad_.empty();}

    bool CoversTriangle(const UV& a,const UV& b,const UV& c,bool wrap=false) const noexcept {
        if(!Valid())return false;
        const Point p=Scale(a),q=Scale(b),r=Scale(c);
        if(!p.Valid() || !q.Valid() || !r.Valid())return false;
        if(wrap && bad_.empty())return true;
        const int left=Floor(std::min({p.x,q.x,r.x})-pad);
        const int right=Floor(std::max({p.x,q.x,r.x})+pad);
        const int top=Floor(std::min({p.y,q.y,r.y})-pad);
        const int bottom=Floor(std::max({p.y,q.y,r.y})+pad);
        if(!wrap && (left<0 || top<0 || right>=width_ || bottom>=height_))return false;
        if(bad_.empty())return true;
        // Don't spend unbounded time on a badly tiled or malformed material.
        if(bottom-top>2*height_+2 || right-left>2*width_+2)return false;

        // Texel (x,y) has center (x+.5,y+.5). Bilinear support plus
        // interpolation margin can touch it only through the rectangle
        // [x-pad,x+1+pad] x [y-pad,y+1+pad]. Project the triangle clipped
        // to this horizontal strip onto X. Keep point and line UVs: a
        // perfectly visible world triangle may have degenerate light UVs.
        for(int y=top;y<=bottom;++y){
            const int row=wrap?Repeat(y,height_):y;
            if(ClearRange(row,left,right,wrap))continue;
            const double lo=y-pad,hi=y+1+pad;
            double xMin=limit+1,xMax=-limit-1;
            IncludeEdge(p,q,lo,hi,xMin,xMax);
            IncludeEdge(q,r,lo,hi,xMin,xMax);
            IncludeEdge(r,p,lo,hi,xMin,xMax);
            if(!(xMin<=xMax))return false;
            const int l=Floor(xMin-pad);
            const int h=Floor(xMax+pad);
            if(l<left || h>right || !ClearRange(row,l,h,wrap))return false;
        }
        return true;
    }

    template<class Indices,class ReadUV>
    bool CoversIndexed(const Indices& indices,std::size_t vertexCount,ReadUV read,bool wrap=false) const {
        if(!Valid() || !indices.size() || indices.size()%3!=0)return false;
        for(std::size_t i=0;i<indices.size();i+=3){
            const auto a=static_cast<std::size_t>(indices[i]);
            const auto b=static_cast<std::size_t>(indices[i+1]);
            const auto c=static_cast<std::size_t>(indices[i+2]);
            if(a>=vertexCount || b>=vertexCount || c>=vertexCount ||
               !CoversTriangle(read(a),read(b),read(c),wrap))return false;
        }
        return true;
    }

    template<class Mesh,class Batch>
    bool Covers(const Mesh& mesh,const Batch& batch,bool lightUv=true,bool wrap=false) const {
        const auto first=static_cast<std::size_t>(batch.firstIndex);
        const auto count=static_cast<std::size_t>(batch.indexCount);
        if(first>mesh.indices.size() || count>mesh.indices.size()-first)return false;
        return CoversIndexed(std::span(mesh.indices).subspan(first,count),mesh.vertices.size(),
            [&](std::size_t i)->UV{
                const auto& v=mesh.vertices[i];
                return lightUv?UV{v.lightUv[0],v.lightUv[1]}:UV{v.uv[0],v.uv[1]};
            },wrap);
    }

private:
    using Word=std::uint64_t;
    // 0.5 texel to cover both bilinear neighbors + 0.25 for interpolation,
    // plus a dyadic arithmetic margin. Float inputs times these integer
    // dimensions are exactly representable in double; enforce a finite
    // coordinate domain before floor, integral conversion or row iteration.
    static constexpr double pad=.75+1./1048576.;
    static constexpr double limit=65536.;
    struct Point {
        double x,y;
        bool Valid() const noexcept {return std::abs(x)<=limit && std::abs(y)<=limit;}
    };
    Point Scale(const UV& p) const noexcept {return {double(p[0])*width_,double(p[1])*height_};}
    static int Floor(double x) noexcept {return static_cast<int>(std::floor(x));}
    static int Repeat(int x,int n) noexcept {const int r=x%n;return r<0?r+n:r;}
    static void IncludeEdge(Point a,Point b,double lo,double hi,double& left,double& right) noexcept {
        if(a.y>b.y)std::swap(a,b);
        if(b.y<lo || a.y>hi)return;
        double x0=a.x,x1=b.x;
        // For horizontal or almost horizontal edges retain the entire
        // X range. Never discard an edge on the basis of small area.
        if(b.y-a.y>1./65536.){
            const double inv=1./(b.y-a.y);
            if(a.y<lo)x0=a.x+(b.x-a.x)*std::clamp((lo-a.y)*inv,0.,1.);
            if(b.y>hi)x1=a.x+(b.x-a.x)*std::clamp((hi-a.y)*inv,0.,1.);
        }
        left=std::min(left,std::min(x0,x1));
        right=std::max(right,std::max(x0,x1));
    }
    bool ClearRange(int y,int l,int r,bool wrap) const noexcept {
        if(!wrap || (l>=0 && r<width_))return Clear(y,l,r);
        const int n=r-l+1;
        if(n>=width_)return Clear(y,0,width_-1);
        l=Repeat(l,width_);r=l+n-1;
        if(r<width_)return Clear(y,l,r);
        return Clear(y,l,width_-1) && Clear(y,0,r-width_);
    }
    bool Clear(int y,int l,int r) const noexcept {
        const int i=l>>6,j=r>>6;
        const auto* row=bad_.data()+y*words_;
        const Word from=~Word{0}<<(l&63),through=~Word{0}>>(63-(r&63));
        if(i==j)return (row[i]&from&through)==0;
        if((row[i]&from) || (row[j]&through))return false;
        if(i+1==j)return true;
        if(!prefix_.empty()){
            const auto* sum=prefix_.data()+y*(words_+1);
            return sum[j]==sum[i+1];
        }
        for(int k=i+1;k<j;++k)if(row[k])return false;
        return true;
    }
    int width_{},height_{},words_{};
    bool uniform_{};
    std::vector<Word> bad_;
    std::vector<std::uint16_t> prefix_;
};

} // namespace pal4::vulkan
