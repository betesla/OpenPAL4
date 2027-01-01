#pragma once
// Private manifest-time layout. Do not add placement state to the SDK System,
// Panel or Control: each client consumes the same final logical rectangles.
#include "ui_system.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace pal4::mods::ui::layout {
struct Policy {
    bool movable{};
    std::vector<float> margins;
};
struct Block {
    std::string left, right;
};
inline bool Overlap(const Control& a,const Control& b) {
    return a.x<b.x+b.width && b.x<a.x+a.width && a.y<b.y+b.height && b.y<a.y+a.height;
}
inline std::string Name(const Panel& p,const Control& c) {
    return p.owner+"/"+p.id+"/"+c.id;
}
inline bool Conflict(const Panel& a,const Panel& b,Block& why) {
    for(const auto& x:a.controls)for(const auto& y:b.controls)if(Overlap(x,y)){
        why={Name(a,x),Name(b,y)};
        return true;
    }
    return false;
}
[[noreturn]] inline void Reject(const Block& b,const char* why) {
    throw std::invalid_argument("overlapping UI resources: "+b.left+" and "+b.right+"; "+why);
}

// Search translations, not screen pixels. For each (moving button, obstacle)
// pair the forbidden offsets form an OPEN rectangle. Sweep its start/end rows
// with prefix sums. At most (801*601) cells and 2*32*(15*32+1) events per try.
// Zero offset was already rejected. A tight fit is allowed on the second pass.
inline bool Place(Panel& p,const Policy& policy,const std::vector<const Panel*>& placed,int gap) {
    int l=-800,r=800,t=-600,b=600;
    for(std::size_t i=0;i<p.controls.size();++i){
        const auto& c=p.controls[i];
        const double m=policy.margins[i];
        l=std::max(l,int(std::ceil(m-c.x)));
        r=std::min(r,int(std::floor(800.-m-c.x-c.width)));
        t=std::max(t,int(std::ceil(m-c.y)));
        b=std::min(b,int(std::floor(600.-m-c.y-c.height)));
    }
    if(l>r || t>b)return false;
    struct Edge {int x,end,delta;};
    std::vector<std::vector<Edge>> rows(b-t+1);
    auto forbid=[&](const Control& c,double x,double y,double w,double h){
        const int x0=std::max(l,int(std::floor(x-gap-c.x-c.width))+1);
        const int x1=std::min(r,int(std::ceil(x+w+gap-c.x))-1);
        const int y0=std::max(t,int(std::floor(y-gap-c.y-c.height))+1);
        const int y1=std::min(b,int(std::ceil(y+h+gap-c.y))-1);
        if(x0>x1 || y0>y1)return;
        rows[y0-t].push_back({x0-l,x1-l+1,1});
        if(y1<b)rows[y1-t+1].push_back({x0-l,x1-l+1,-1});
    };
    for(const auto& c:p.controls){
        forbid(c,680,8,118,40);
        for(const auto* panel:placed)for(const auto& d:panel->controls)
            forbid(c,d.x,d.y,d.width,d.height);
    }
    std::vector<int> edge(r-l+2);
    // Nearest in logical pixels, prefer the original column, then down.
    std::array<int,4> best{2000000,0,0,0};
    int dx=0,dy=0;
    for(int y=t;y<=b;++y){
        for(const auto& e:rows[y-t]){edge[e.x]+=e.delta;edge[e.end]-=e.delta;}
        int covered=0;
        for(int x=l;x<=r;++x){
            covered+=edge[x-l];
            if(covered || (!x && !y))continue;
            const std::array<int,4> score{x*x+y*y,std::abs(x),-y,x};
            if(score<best){best=score;dx=x;dy=y;}
        }
    }
    if(!dx && !dy)return false;
    // Recheck actual float extents (including fractional anchors) before commit.
    auto moved=p.controls;
    for(std::size_t i=0;i<moved.size();++i){
        auto& c=moved[i];
        c.x+=float(dx);c.y+=float(dy);
        const float m=policy.margins[i];
        if(c.x<m || c.y<m || c.x+c.width>800-m || c.y+c.height>600-m ||
           (c.x<798 && c.x+c.width>680 && c.y<48 && c.y+c.height>8))return false;
        for(std::size_t j=0;j<i;++j)if(Overlap(c,moved[j]))return false;
        for(const auto* panel:placed)for(const auto& d:panel->controls)if(Overlap(c,d))return false;
    }
    p.controls.swap(moved);
    return true;
}

inline void Resolve(std::vector<Panel>& panels,const std::vector<Policy>& rules) {
    if(panels.size()<2)return;
    std::vector<std::size_t> order(panels.size()),pending;
    std::iota(order.begin(),order.end(),std::size_t{0});
    std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){
        if(rules[a].movable!=rules[b].movable)return !rules[a].movable;
        return panels[a].controls.size()>panels[b].controls.size();
    });
    Block block;
    for(std::size_t i=0;i<panels.size();++i)for(std::size_t j=0;j<i;++j)
        if(panels[i].owner==panels[j].owner && Conflict(panels[i],panels[j],block))
            Reject(block,"fix intersecting declarations within this package");
    // Reserve all unaffected rectangles before moving anything. Preserve the
    // manifest iteration order of panels/controls for MCP, bindings and focus.
    std::vector<const Panel*> placed;
    std::vector<Block> collisions;
    for(auto i:order){
        const auto& p=panels[i];
        if(std::none_of(placed.begin(),placed.end(),[&](auto other){return Conflict(p,*other,block);})){
            placed.push_back(&p);
        }else{
            if(!rules[i].movable)Reject(block,"fixed layouts; change one layout or disable a panel");
            pending.push_back(i);
            collisions.push_back(block);
        }
    }
    for(std::size_t n=0;n<pending.size();++n){
        const auto i=pending[n];
        if(!Place(panels[i],rules[i],placed,4) && !Place(panels[i],rules[i],placed,0))
            Reject(collisions[n],"no safe whole-panel offset; reduce or disable a panel");
        placed.push_back(&panels[i]);
    }
}
}
