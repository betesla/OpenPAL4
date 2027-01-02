#pragma once

#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace pal4::vulkan {

// A static, already expanded triangle list. The caller retains immutable
// vertices and indices, and independently checks material, culling, target
// and blend eligibility at draw time. No mesh or texture pointers escape.
class DuplicateCard {
    struct Quad {
        std::uint8_t packed{};
        unsigned Edge()const noexcept{return packed&3u;}
        unsigned Fourth()const noexcept{return packed>>2;}
    };
    std::uint8_t count_{};
    Quad first_{},second_{};

    template<class Values>
    static bool Same(const Values& a,const Values& b) noexcept {
        for(unsigned i=0;i<a.size();++i)
            if(std::bit_cast<std::uint32_t>(a[i])!=std::bit_cast<std::uint32_t>(b[i]))return false;
        return true;
    }
    template<class Vertex>
    static bool Valid(const Vertex& v) noexcept {
        for(float x:v.position)if(!std::isfinite(x))return false;
        for(float x:v.uv)if(!std::isfinite(x))return false;
        for(float x:v.lightUv)if(!std::isfinite(x))return false;
        for(float x:v.color)if(!(x>=0.f && x<=1.f))return false;
        return v.color[3]==1.f;
    }

    struct Point {double x,y,err;};
    static bool Transform(const std::array<float,3>& p,const std::array<float,16>& m,
                          double (&clip)[4],double (&error)[4]) noexcept {
        for(unsigned i=0;i<4;++i){
            const double x=double(m[i])*p[0],y=double(m[i+4])*p[1],z=double(m[i+8])*p[2];
            const double sum=std::abs(x)+std::abs(y)+std::abs(z)+std::abs(double(m[i+12]));
            if(!(sum<=std::numeric_limits<float>::max()*.5))return false;
            clip[i]=x+y+z+m[i+12];
            error[i]=8.*(std::numeric_limits<float>::epsilon()*sum+std::numeric_limits<float>::min());
        }
        return true;
    }
    static bool Project(const std::array<float,3>& p,const std::array<float,16>& m,Point& out) noexcept {
        double clip[4],error[4];
        if(!Transform(p,m,clip,error))return false;
        const double w=clip[3],minW=w-error[3];
        if(!(minW>1.e-5 && clip[2]>error[2] && clip[2]+error[2]<minW))return false;
        // Perspective division including uncertainty of W. Leave a full
        // 1/16 pixel of snap tolerance on each axis at >=640x360.
        out.x=clip[0]/w;out.y=clip[1]/w;
        const double ex=(error[0]+std::abs(out.x)*error[3])/minW;
        const double ey=(error[1]+std::abs(out.y)*error[3])/minW;
        out.err=(ex>ey?ex:ey)+1./2880.;
        return std::abs(out.x)<16. && std::abs(out.y)<16.;
    }
    static int Side(const Point& a,const Point& b,const Point& c) noexcept {
        const double x=b.x-a.x,y=b.y-a.y,u=c.x-a.x,v=c.y-a.y;
        const double e=a.err+b.err,f=a.err+c.err;
        const double margin=(std::abs(x)+std::abs(y))*f+(std::abs(u)+std::abs(v))*e+2.*e*f;
        const double det=x*v-y*u;
        return det>margin?1:det< -margin?-1:0;
    }
    // The two crossed quads are independent. A folded group always stays
    // before the next group, in both the solid and fringe subpasses.
    struct Homogeneous {
        double x,y,w,scale,uncertainty;
    };
    static bool ClipPoint(const std::array<float,3>& p,const std::array<float,16>& m,Homogeneous& out) noexcept {
        double clip[4],errors[4];
        if(!Transform(p,m,clip,errors))return false;
        const double scale=std::max({std::abs(clip[0]),std::abs(clip[1]),std::abs(clip[3])});
        const double error=std::max({errors[0],errors[1],errors[3]});
        if(!(scale>1.e-5 && std::abs(clip[3])>error+1.e-5))return false;
        out={clip[0],clip[1],clip[3],scale,error+scale/2880.};
        return true;
    }
    static int Orientation(const Homogeneous& a,const Homogeneous& b,const Homogeneous& c) noexcept {
        const double d=a.x*(b.y*c.w-b.w*c.y)-a.y*(b.x*c.w-b.w*c.x)+a.w*(b.x*c.y-b.y*c.x);
        const double upper=(a.scale+a.uncertainty)*(b.scale+b.uncertainty)*(c.scale+c.uncertainty);
        const double margin=6.*(upper-a.scale*b.scale*c.scale)+64.*std::numeric_limits<double>::epsilon()*upper;
        return d>margin?1:d< -margin?-1:0;
    }
    // Work in x,y,w, not post-divide coordinates. Clipping preserves
    // nonnegative barycentric weights. Each surviving fragment lies in
    // w>0 and so stays on the side of the original shared edge selected
    // by its triangle's third vertex, even if an endpoint is behind us.
    template<class Mesh>
    static bool Convex(const Mesh& mesh,const std::array<float,16>& m,unsigned base,Quad quad) noexcept {
        const auto edge=quad.Edge();
        const auto at=[&](unsigned i,Homogeneous& h){
            return ClipPoint(mesh.vertices[mesh.indices[base+i]].position,m,h);
        };
        Homogeneous a,b,c,d;
        if(!at(edge,a) || !at((edge+1)%3,b) || !at((edge+2)%3,c) || !at(quad.Fourth(),d))return false;
        const int s=Orientation(a,b,c),t=Orientation(c,d,a);
        return s && t && Orientation(a,b,d)==-s && Orientation(c,d,b)==-t;
    }

public:
    template<class Mesh>
    static DuplicateCard Prepare(const Mesh& mesh) noexcept {
        const auto n=mesh.indices.size();
        if((n!=6 && n!=12 && n!=24) || mesh.batches.size()!=1 ||
           mesh.batches[0].firstIndex!=0 || mesh.batches[0].indexCount!=n)return {};
        for(auto index:mesh.indices)
            if(index>=mesh.vertices.size() || !Valid(mesh.vertices[index]))return {};
        const auto vertex=[&](unsigned i)->const auto&{return mesh.vertices[mesh.indices[i]];};
        const auto same=[&](unsigned i,unsigned j){
            const auto& a=vertex(i);const auto& b=vertex(j);
            return Same(a.position,b.position) && Same(a.uv,b.uv) &&
                   Same(a.color,b.color) && Same(a.lightUv,b.lightUv);
        };
        // A reversed face can start at any corner, and the two back
        // triangles can occur in either order. Match each exactly once.
        const auto reversed=[&](unsigned front,unsigned back){
            for(unsigned i=0;i<3;++i)
                if(same(front,back+i) && same(front+1,back+(i+2)%3) && same(front+2,back+(i+1)%3))
                    return true;
            return false;
        };
        DuplicateCard card;
        if(n==6){
            if(reversed(0,3))card.count_=3;
            return card;
        }
        // Each front pair must share an oppositely traversed diagonal.
        // Its two reversed copies must be adjacent, not interleaved with
        // another pair: source-over is order dependent.
        const auto quad=[&](unsigned offset,Quad& corners){
            const auto back=[&](unsigned a,unsigned b){return reversed(offset+a,offset+b);};
            if(!(back(0,6)&&back(3,9)) && !(back(0,9)&&back(3,6)))return false;
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){
                if(!same(offset+i,offset+3+(j+1)%3) || !same(offset+(i+1)%3,offset+3+j))continue;
                corners.packed=static_cast<std::uint8_t>(i | ((3+(j+2)%3)<<2));
                return true;
            }
            return false;
        };
        if(!quad(0,card.first_))return {};
        if(n==24 && !quad(12,card.second_))return {};
        card.count_=static_cast<std::uint8_t>(n/2);
        return card;
    }

    template<class Mesh>
    std::uint32_t FoldedIndexCount(const Mesh& mesh,const std::array<float,16>& mvp)const noexcept {
        if(!count_)return 0;
        if(count_==12){
            return Convex(mesh,mvp,0,first_) &&
                   Convex(mesh,mvp,12,second_)?12u:0u;
        }
        const auto point=[&](unsigned i,Point& p){
            return Project(mesh.vertices[mesh.indices[i]].position,mvp,p);
        };
        Point a,b,c,d;
        const auto edge=first_.Edge();
        if(!point(edge,a) || !point((edge+1)%3,b) || !point((edge+2)%3,c))return 0;
        const int side=Side(a,b,c);
        if(!side)return 0;
        if(count_==3)return 3;
        // Nearly planar cards can fold in projection when seen edge-on.
        // Require strict convexity in this view, not a local-space epsilon.
        if(!point(first_.Fourth(),d) || Side(a,b,d)!=-side)return 0;
        const int opposite=Side(c,d,a);
        return opposite && Side(c,d,b)==-opposite?6u:0u;
    }
};
}
