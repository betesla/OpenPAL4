#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <utility>
namespace pal4::rmlui::detail {
struct SourceFrameWindow {
    bool title{true},moving{true},sizing{true};float title_height{},border{8.f};
    std::array<float,4> minimum{},maximum{1.f,0.f,1.f,0.f};
};
// Page-owned presentation gesture. Bounds are source scale/offset pairs, and
// returned rectangles stay in the caller's local800x600 design coordinates.
class FrameWindowInput final {
    enum Part : unsigned {none=0,left=1,right=2,top=4,bottom=8,move=16};
    std::string name_;unsigned part_{};std::array<float,4> origin_{};
    std::array<float,2> pointer_{},minimum_{},maximum_{};
public:
    const std::string& Name()const{return name_;}
    bool Active()const{return part_!=none;}
    bool Resizing()const{return Active()&&part_!=move;}
    void Cancel(){part_=none;name_.clear();}
    bool Begin(std::string name,const SourceFrameWindow& source,const std::array<float,4>& design,
        const std::array<float,4>& local,const std::array<float,2>& pointer,const std::array<float,2>& parent){
        Cancel();const float x=pointer[0]-design[0],y=pointer[1]-design[1];
        if(x<0||y<0||x>=design[2]||y>=design[3])return false;
        // Original automatic Titlebar receives input before the outer frame,
        // including its top corners. A nonmoving title still covers that area.
        if(source.title&&y<source.title_height){if(!source.moving)return false;part_=move;}
        else if(source.sizing){
            if(x<source.border)part_|=left;else if(x>=design[2]-source.border)part_|=right;
            if(y<source.border)part_|=top;else if(y>=design[3]-source.border)part_|=bottom;
        }
        if(!Active())return false;
        name_=std::move(name);origin_=local;pointer_=pointer;
        for(unsigned axis=0;axis<2;++axis){
            minimum_[axis]=std::max(0.f,source.minimum[2*axis]*parent[axis]+source.minimum[2*axis+1]);
            maximum_[axis]=std::max(minimum_[axis],source.maximum[2*axis]*parent[axis]+source.maximum[2*axis+1]);
        }return true;
    }
    std::array<float,4> Move(float x,float y)const{
        auto result=origin_;const float dx=x-pointer_[0],dy=y-pointer_[1];
        if(part_==move){result[0]+=dx;result[1]+=dy;return result;}
        if(part_&left){result[2]=std::clamp(origin_[2]-dx,minimum_[0],maximum_[0]);result[0]+=origin_[2]-result[2];}
        if(part_&right)result[2]=std::clamp(origin_[2]+dx,minimum_[0],maximum_[0]);
        if(part_&top){result[3]=std::clamp(origin_[3]-dy,minimum_[1],maximum_[1]);result[1]+=origin_[3]-result[3];}
        if(part_&bottom)result[3]=std::clamp(origin_[3]+dy,minimum_[1],maximum_[1]);
        return result;
    }
};
}
