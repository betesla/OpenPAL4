#include "sector_tree.h"
#include <rw.h>
#include <cmath>
#include <functional>
#include <stdexcept>

namespace pal4::graphics {
namespace {
void Require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
float Component(const rw::V3d& value,unsigned axis){return axis==0?value.x:axis==1?value.y:value.z;}
void SetComponent(rw::V3d& value,unsigned axis,float component){if(axis==0)value.x=component;else if(axis==1)value.y=component;else value.z=component;}
bool VisibleBox(const rw::Camera& camera,const rw::BBox& box){
    const auto& f=camera.frustumBoundBox;
    if(box.inf.x>f.sup.x||box.sup.x<f.inf.x||box.inf.y>f.sup.y||box.sup.y<f.inf.y||box.inf.z>f.sup.z||box.sup.z<f.inf.z)return false;
    for(const auto& entry:camera.frustumPlanes){const auto& p=entry.plane;const auto& n=p.normal;
        const float x=n.x>=0?box.inf.x:box.sup.x,y=n.y>=0?box.inf.y:box.sup.y,z=n.z>=0?box.inf.z:box.sup.z;
        if((n.x*x+n.y*y)+n.z*z>p.distance)return false;
    }
    return true;
}
}
SectorTree::SectorTree(const portable::BspWorldSource& source):root_(source.root),planes_(source.planes),boxes_(source.sectors.size()){
    Require(!boxes_.empty()&&boxes_.size()<=100000&&planes_.size()<=100000,"librw sector tree: invalid node counts");
    rw::BBox world{{source.maximum[0],source.maximum[1],source.maximum[2]},{source.minimum[0],source.minimum[1],source.minimum[2]}};
    for(unsigned axis=0;axis<3;++axis)Require(std::isfinite(source.minimum[axis])&&std::isfinite(source.maximum[axis])&&source.minimum[axis]<=source.maximum[axis],"librw sector tree: invalid world bounds");
    std::vector<bool> planesSeen(planes_.size()),sectorsSeen(boxes_.size());
    std::function<void(portable::BspSourceNode,rw::BBox,unsigned)> walk=[&](auto node,auto box,unsigned depth){
        Require(depth<=256,"librw sector tree: depth limit");
        if(node.leaf){Require(node.index<boxes_.size()&&!sectorsSeen[node.index],"librw sector tree: invalid/shared leaf");sectorsSeen[node.index]=true;boxes_[node.index]=box;return;}
        Require(node.index<planes_.size()&&!planesSeen[node.index],"librw sector tree: cycle/shared plane");planesSeen[node.index]=true;
        const auto& p=planes_[node.index];Require((p.type==0||p.type==4||p.type==8)&&std::isfinite(p.value)&&std::isfinite(p.leftValue)&&std::isfinite(p.rightValue),"librw sector tree: invalid split");
        auto left=box,right=box;SetComponent(left.sup,p.type/4,p.leftValue);SetComponent(right.inf,p.type/4,p.rightValue);
        walk(p.children[0],left,depth+1);walk(p.children[1],right,depth+1);
    };
    walk(root_,world,0);
    for(bool seen:planesSeen)Require(seen,"librw sector tree: unreachable plane");
    for(bool seen:sectorsSeen)Require(seen,"librw sector tree: unreachable leaf");
}
std::vector<std::uint32_t> SectorTree::Membership(const rw::Sphere& sphere)const{
    for(float value:{sphere.center.x,sphere.center.y,sphere.center.z,sphere.radius})Require(std::isfinite(value),"librw sector tree: non-finite sphere");
    Require(sphere.radius>=0,"librw sector tree: negative sphere");std::vector<std::uint32_t> result;
    std::function<void(portable::BspSourceNode)> walk=[&](auto node){
        if(node.leaf){result.push_back(node.index);return;}
        const auto& p=planes_[node.index];const auto center=Component(sphere.center,p.type/4);
        // Public association enumeration is the reverse of left-to-right leaf
        // discovery. Explicit traversal avoids an address-dependent container.
        if(center+sphere.radius>=p.rightValue)walk(p.children[1]);
        if(center-sphere.radius<=p.leftValue)walk(p.children[0]);
    };
    walk(root_);return result;
}
SectorTree::~SectorTree()=default;
std::span<const rw::BBox> SectorTree::Bounds()const{return boxes_;}
std::vector<std::uint32_t> SectorTree::Visible(const rw::Camera& camera,portable::WorldRenderOrder order)const{
    Require(camera.getFrame()!=nullptr,"librw sector tree: camera frame missing");
    const auto eye=camera.getFrame()->getLTM()->pos;std::vector<std::uint32_t> result;
    std::function<void(portable::BspSourceNode)> walk=[&](auto node){
        if(node.leaf){if(VisibleBox(camera,boxes_[node.index]))result.push_back(node.index);return;}
        const auto& p=planes_[node.index];unsigned first=Component(eye,p.type/4)<=p.value?0:1;
        if(order==portable::WorldRenderOrder::back_to_front)first=1-first;
        walk(p.children[first]);walk(p.children[1-first]);
    };
    walk(root_);return result;
}
}
