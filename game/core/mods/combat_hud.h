#pragma once
#include "core/combat/status_icons.h"
#include "core/effects/render_device.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace pal4::mods::hud {
enum class Field { Health, Rage, Spirit };
enum class Order { Stage, NearFirst, FarFirst, LowHealth };
enum class IconOrder { Source, Ascending, TimedFirst };
struct Row {
    Field field;
    std::string label,track;
};
struct Panel {
    bool overhead{},tooltip{},statuses{};
    Order order{};
    IconOrder iconOrder{};
    unsigned columns{6};
    std::vector<Row> rows;
};
struct Layout {
    std::optional<Panel> monsters,party;
    bool empty() const noexcept {return !monsters && !party;}
};
Layout Mounted();

struct Meter {
    int value{},limit{};
    float fraction() const noexcept {
        return limit>0?std::clamp(float(value)/limit,0.f,1.f):0.f;
    }
};
struct Anchor {float x,y,depth;};
struct Subject {
    unsigned slot{};
    std::array<Meter,3> values{};
    std::vector<int> icons;
    bool inspected{};
    std::optional<Anchor> anchor;
    Meter meter(Field field) const {return values.at(static_cast<unsigned>(field));}
    bool living() const noexcept {
        return values[0].value>0 && values[0].limit>0 && values[2].value>=0 && values[2].limit>=0;
    }
};
struct Snapshot {
    std::vector<Subject> monsters,party;
};
inline std::vector<int> Icons(std::span<const std::int32_t> permanent,std::span<const std::int32_t> timed,
                              IconOrder order){
    std::array<bool,kStatusImages.size()> used{};
    std::vector<int> icons;
    if(order==IconOrder::TimedFirst)std::swap(permanent,timed);
    for(auto ids:{permanent,timed})for(auto id:ids)
        if(id>0 && static_cast<unsigned>(id)<=used.size() && !std::exchange(used[id-1],true))
            icons.push_back(id);
    if(order==IconOrder::Ascending)std::sort(icons.begin(),icons.end());
    return icons;
}
inline void Sort(std::vector<Subject>& subjects,Order order){
    if(order==Order::Stage)return;
    std::stable_sort(subjects.begin(),subjects.end(),[order](const Subject& a,const Subject& b){
        if(order==Order::LowHealth)return a.values[0].fraction()<b.values[0].fraction();
        if(!a.anchor || !b.anchor)return bool(a.anchor) && !b.anchor;
        return order==Order::NearFirst?a.anchor->depth<b.anchor->depth:a.anchor->depth>b.anchor->depth;
    });
}

// Clip a vertical model axis against the top plane in camera space. Clamping
// a projected off-screen head would show bars for actors that are not in view.
inline std::optional<Anchor> Project(const portable::RenderCamera& camera,
                                    std::array<float,3> head,float bottom,int w,int h){
    if(w<=0 || h<=0 || !(camera.viewWindow[0]>0 && camera.viewWindow[1]>0))return {};
    auto dot=[&](const auto& axis){
        float v=0;
        for(int i=0;i<3;++i)v+=(head[i]-camera.eye[i])*axis[i];
        return v;
    };
    const bool perspective=camera.projection==portable::RenderProjection::perspective;
    auto denominator=[&]{return perspective?dot(camera.at):1.f;};
    const float plane=denominator()*camera.viewWindow[1]-dot(camera.up);
    if(plane<0){
        if(!(bottom<head[1]))return {};
        const auto change=(bottom-head[1])*((perspective?camera.at[1]*camera.viewWindow[1]:0)-camera.up[1]);
        if(!(change>=-plane))return {};
        head[1]+=(bottom-head[1])*(-plane/change);
    }
    const auto z=dot(camera.at);
    if(!std::isfinite(z) || z<camera.nearPlane || z>camera.farPlane || !(denominator()>0))return {};
    const auto x=(.5f-dot(camera.right)/(2.f*camera.viewWindow[0]*denominator()))*w;
    const auto y=plane<0?0.f:(.5f-dot(camera.up)/(2.f*camera.viewWindow[1]*denominator()))*h;
    if(!(x>=0 && x<=w && y>=0 && y<=h))return {};
    return Anchor{x,y,z};
}

inline std::string Annotation(const Panel& panel,const Subject& subject){
    std::string text;
    if(panel.tooltip)for(const auto& row:panel.rows){
        const auto meter=subject.meter(row.field);
        text+="\n"+row.label+"："+std::to_string(meter.value)+"/"+std::to_string(meter.limit);
    }
    // The native monster panel owns the description and the status row even
    // when a player has disabled both extra numeric projections.
    for(std::size_t i=0;i<subject.icons.size();i++){
        if(i%panel.columns==0)text+="\n";
        text+="<image set=\"kuang0\" name=\"";
        text+=kStatusImages.at(subject.icons[i]-1);
        text+="\"/>";
    }
    return text;
}

struct Box {float left,top,width,height;};
inline unsigned Digits(int cap){
    unsigned digits=1;
    while(cap>=10){cap/=10;++digits;}
    return digits;
}
inline Box Position(const Panel& panel,const Subject& actor,int width,int height,float s){
    unsigned digits=3;
    for(const auto& row:panel.rows)digits=std::max(digits,Digits(actor.meter(row.field).limit));
    const float w=(79.f+10.f*digits)*s,h=11.f*panel.rows.size()*s;
    const float icons=actor.icons.empty()?0.f:(1.f+17.f*((actor.icons.size()+panel.columns-1)/panel.columns))*s;
    const float cx=actor.anchor->x;
    auto x=cx-w*.5f,y=std::max(icons+3.f*s,actor.anchor->y-h-12.f*s);
    if(y-icons<height*.12f && x+w>width*.67f){
        if(cx<=width*.75f)x=std::min(width*.67f,cx-14.f*s)-w;
        else y=height*.12f+icons;
    }
    return {std::clamp(x,0.f,std::max(0.f,width-w)),y,w,h};
}
} // namespace pal4::mods::hud
