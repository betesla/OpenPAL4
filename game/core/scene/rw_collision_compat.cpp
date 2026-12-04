#include "core/scene/rw_collision_compat.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <functional>

namespace pal4::portable::rw_collision {
namespace {
void Require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
}
void ValidateTree(const Tree& tree){
    Require(tree.entry_map.empty() || tree.entry_map.size()==tree.entry_count,"invalid collision entry map");
    Require(tree.splits.size()<=65535 && (!tree.splits.empty() || tree.entry_count<255),"invalid collision tree size");
    for(unsigned axis=0;axis<3;++axis)Require(std::isfinite(tree.minimum[axis]) && std::isfinite(tree.maximum[axis]) && tree.minimum[axis]<=tree.maximum[axis],"invalid collision tree bounds");
    for(auto entry:tree.entry_map)Require(entry<tree.entry_count,"invalid collision entry mapping");
    for(const auto& split:tree.splits)for(const auto* sector:{&split.left,&split.right}){
        Require((sector->type&12u)!=12u && std::isfinite(sector->value),"invalid collision sector");
        if(sector->contents==255)Require(sector->index<tree.splits.size(),"invalid collision split index");
        else Require(std::uint32_t(sector->index)+sector->contents<=tree.entry_count,"invalid collision leaf range");
    }
    std::vector<std::uint8_t> state(tree.splits.size());
    std::function<void(std::size_t,unsigned)> visit=[&](std::size_t index,unsigned depth){
        Require(depth<=32 && state[index]!=1,"cyclic or too deep collision tree");if(state[index]==2)return;state[index]=1;
        for(const auto* sector:{&tree.splits[index].left,&tree.splits[index].right})if(sector->contents==255)visit(sector->index,depth+1);
        state[index]=2;
    };
    if(!tree.splits.empty())visit(0,1);
}
LineIterator::LineIterator(const Tree& tree,const Vector3& start,const Vector3& end,std::optional<Vector3> padding)
    :tree_(tree),start_(start){
    if(padding)padding_=*padding;
    else for(unsigned axis=0;axis<3;++axis)padding_[axis]=std::max(std::fabs(start[axis]),std::fabs(end[axis]))*0.000001f;
    float begin=0,end_parameter=1;
    for(unsigned axis=0;axis<3;++axis){
        Require(std::isfinite(start[axis]) && std::isfinite(end[axis]) && std::isfinite(padding_[axis]) && padding_[axis]>=0 && std::isfinite(tree.minimum[axis]) && std::isfinite(tree.maximum[axis]) && tree.minimum[axis]<=tree.maximum[axis],"invalid collision line or bounds");
        delta_[axis]=end[axis]-start[axis];Require(std::isfinite(delta_[axis]),"collision line delta overflow");reciprocal_[axis]=delta_[axis]!=0?1.f/delta_[axis]:0;
        const float lo=tree.minimum[axis]-padding_[axis],hi=tree.maximum[axis]+padding_[axis];
        if(delta_[axis]==0){if(start[axis]<lo || start[axis]>hi)return;continue;}
        float first=(lo-start[axis])*reciprocal_[axis],last=(hi-start[axis])*reciprocal_[axis];if(first>last)std::swap(first,last);
        begin=std::max(begin,first);end_parameter=std::min(end_parameter,last);if(begin>end_parameter)return;
    }
    Require(!tree.splits.empty() || tree.entry_count<255,"invalid collision root");Sector root{};root.contents=tree.splits.empty()?static_cast<std::uint8_t>(tree.entry_count):255;stack_.push_back({root,begin,end_parameter});
}
LineIterator::LineIterator(const Tree& tree,const Vector3& start,const Vector3& end,
                           const Vector3& padding,float begin,float end_parameter)
    :tree_(tree),start_(start),padding_(padding){
    Require(std::isfinite(begin)&&std::isfinite(end_parameter)&&begin<=end_parameter,"invalid world line interval");
    for(unsigned axis=0;axis<3;++axis){
        Require(std::isfinite(start[axis])&&std::isfinite(end[axis])&&std::isfinite(padding[axis])&&padding[axis]>=0,"invalid world line");
        delta_[axis]=end[axis]-start[axis];Require(std::isfinite(delta_[axis]),"world line delta overflow");reciprocal_[axis]=delta_[axis]!=0?1.f/delta_[axis]:0;
    }
    Require(!tree.splits.empty()||tree.entry_count<255,"invalid collision root");Sector root{};root.contents=tree.splits.empty()?static_cast<std::uint8_t>(tree.entry_count):255;stack_.push_back({root,begin,end_parameter});
}
std::optional<EntryRange> LineIterator::NextEntries(){
    std::size_t traversed=0;
    while(!stack_.empty()){
        const auto node=stack_.back();stack_.pop_back();
        if(node.sector.contents!=255){Require(std::uint32_t(node.sector.index)+node.sector.contents<=tree_.entry_count,"invalid collision leaf range");return EntryRange{node.sector.index,node.sector.contents};}
        Require(node.sector.index<tree_.splits.size(),"invalid collision split index");
        Require(++traversed<=tree_.splits.size(),"cyclic collision tree");const auto& split=tree_.splits[node.sector.index];const unsigned axis=(split.left.type&12u)/4u;Require(axis<3 && std::isfinite(split.left.value) && std::isfinite(split.right.value),"invalid collision split");const float direction=delta_[axis];
        const float first=start_[axis]+direction*node.begin,last=start_[axis]+direction*node.end;
        const float left=split.left.value+padding_[axis],right=split.right.value-padding_[axis];
        if(direction>0){
            if(right>last){stack_.push_back({split.left,node.begin,node.end});continue;}
            if(left<first){stack_.push_back({split.right,node.begin,node.end});continue;}
            float right_begin=node.begin,left_end=node.end;
            if(right>first)right_begin=node.begin+(right-first)*reciprocal_[axis];
            if(left<last)left_end=node.end+(left-last)*reciprocal_[axis];
            stack_.push_back({split.right,right_begin,node.end});stack_.push_back({split.left,node.begin,left_end});
        }else{
            if(left<last){stack_.push_back({split.right,node.begin,node.end});continue;}
            if(right>first){stack_.push_back({split.left,node.begin,node.end});continue;}
            float left_begin=node.begin,right_end=node.end;
            if(left<first)left_begin=node.begin+(left-first)*reciprocal_[axis];
            if(right>last)right_end=node.end+(right-last)*reciprocal_[axis];
            stack_.push_back({split.left,left_begin,node.end});stack_.push_back({split.right,node.begin,right_end});
        }
        Require(stack_.size()<=33,"collision tree depth exceeds SDK limit");
    }
    return {};
}
void LineIterator::SetFarClip(float fraction){
    Require(std::isfinite(fraction),"invalid collision far clip");
    std::erase_if(stack_,[&](const Node& node){return node.begin>fraction;});
    for(auto& node:stack_)if(node.end>fraction)node.end=fraction;
}
}
