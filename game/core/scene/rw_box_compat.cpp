#include "core/scene/rw_box_compat.h"
#include <cmath>
#include <stdexcept>
namespace pal4::portable::rw_collision {
namespace {
void Need(bool value,const char* message){if(!value)throw std::invalid_argument(message);}
void Box(const Vector3& minimum,const Vector3& maximum){
    for(unsigned axis=0;axis<3;++axis)Need(std::isfinite(minimum[axis])&&std::isfinite(maximum[axis])&&minimum[axis]<=maximum[axis],"invalid collision query box");
}
}
WorldBoxIterator::WorldBoxIterator(const BspWorldSource& world,const Vector3& minimum,const Vector3& maximum)
    :world_(world),minimum_(minimum),maximum_(maximum){
    Box(minimum,maximum);
    // SDK Init pushes the actual root without a world-AABB rejection. A
    // candidate leaf is not a final geometric hit, including exterior queries.
    stack_.push_back({world.root,0});
}
std::optional<std::uint32_t> WorldBoxIterator::NextSector(){
    while(!stack_.empty()){
        const auto node=stack_.back();stack_.pop_back();Need(node.depth<=64,"BOX world tree exceeds SDK depth");
        if(node.source.leaf){Need(node.source.index<world_.sectors.size(),"BOX world leaf index");return node.source.index;}
        Need(node.source.index<world_.planes.size(),"BOX world plane index");const auto& plane=world_.planes[node.source.index];
        Need((plane.type==0||plane.type==4||plane.type==8)&&std::isfinite(plane.leftValue)&&std::isfinite(plane.rightValue),"BOX world plane invalid");
        const auto axis=plane.type/4;
        if(maximum_[axis]<plane.rightValue)stack_.push_back({plane.children[0],node.depth+1});
        else {
            stack_.push_back({plane.children[1],node.depth+1});
            if(minimum_[axis]<=plane.leftValue)stack_.push_back({plane.children[0],node.depth+1});
        }
        Need(stack_.size()<=65,"BOX world stack exceeds SDK capacity");
    }
    return {};
}
BoxIterator::BoxIterator(const Tree& tree,const Vector3& outerMinimum,const Vector3& outerMaximum,
    const Vector3& innerMinimum,const Vector3& innerMaximum)
    :tree_(tree),outerMinimum_(outerMinimum),outerMaximum_(outerMaximum),innerMinimum_(innerMinimum),innerMaximum_(innerMaximum){
    Box(outerMinimum,outerMaximum);Box(innerMinimum,innerMaximum);Box(tree.minimum,tree.maximum);
    for(unsigned axis=0;axis<3;++axis)if(tree.minimum[axis]>outerMaximum[axis]||tree.maximum[axis]<outerMinimum[axis])return;
    std::uint32_t flags{};
    for(unsigned axis=0;axis<3;++axis){
        if(tree.minimum[axis]<innerMinimum[axis])flags|=1u<<(2*axis);
        if(tree.maximum[axis]>innerMaximum[axis])flags|=2u<<(2*axis);
    }
    Need(!tree.splits.empty()||tree.entry_count<255,"BOX collision root invalid");
    Sector root;root.contents=tree.splits.empty()?static_cast<std::uint8_t>(tree.entry_count):255;
    stack_.push_back({root,flags});
}
std::optional<BoxEntryRange> BoxIterator::NextEntries(){
    unsigned descended{};
    while(!stack_.empty()){
        const auto node=stack_.back();stack_.pop_back();
        if(node.sector.contents!=255){
            Need(std::uint32_t(node.sector.index)+node.sector.contents<=tree_.entry_count,"BOX collision leaf invalid");
            return BoxEntryRange{node.sector.index,node.sector.contents,node.flags};
        }
        Need(node.sector.index<tree_.splits.size()&&++descended<=33,"BOX collision split/depth invalid");
        if(node.flags==0){
            // A fully contained subtree is one contiguous SDK entry range.
            // Follow its two extreme paths instead of enumerating/sorting leaves.
            auto first=node.sector,last=node.sector;
            for(unsigned count=0;first.contents==255;++count){Need(first.index<tree_.splits.size()&&count<32,"BOX contained left path invalid");first=tree_.splits[first.index].left;}
            for(unsigned count=0;last.contents==255;++count){Need(last.index<tree_.splits.size()&&count<32,"BOX contained right path invalid");last=tree_.splits[last.index].right;}
            const auto end=std::uint32_t(last.index)+last.contents;
            Need(first.index<=end&&end<=tree_.entry_count,"BOX contained range invalid");
            return BoxEntryRange{first.index,static_cast<std::uint16_t>(end-first.index),0};
        }
        const auto& split=tree_.splits[node.sector.index];const unsigned axis=(split.left.type&12u)/4u;
        Need(axis<3&&std::isfinite(split.left.value)&&std::isfinite(split.right.value),"BOX collision split axis/value invalid");
        if(outerMaximum_[axis]<split.right.value)stack_.push_back({split.left,node.flags});
        else if(outerMinimum_[axis]>split.left.value)stack_.push_back({split.right,node.flags});
        else {
            auto leftFlags=node.flags,rightFlags=node.flags;
            if(innerMaximum_[axis]>=split.left.value)leftFlags&=~(2u<<(2*axis));
            if(innerMinimum_[axis]<=split.right.value)rightFlags&=~(1u<<(2*axis));
            stack_.push_back({split.right,rightFlags});stack_.push_back({split.left,leftFlags});
        }
        Need(stack_.size()<=33,"BOX collision stack exceeds SDK capacity");
    }
    return {};
}
}
