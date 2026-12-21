#include "core/compat/rw_world_line.h"
#include "core/scene/rw_collision_triangle.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::portable::rw_collision {
namespace {void Need(bool ok,const char* why){if(!ok)throw std::invalid_argument(why);}}
WorldLineIterator::WorldLineIterator(const BspWorldSource& world,const Vector3& start,const Vector3& end):world_(world),start_(start){
    for(unsigned i=0;i<3;++i){Need(std::isfinite(start[i])&&std::isfinite(end[i]),"invalid world line");delta_[i]=end[i]-start[i];Need(std::isfinite(delta_[i]),"world line overflow");reciprocal_[i]=delta_[i]!=0?1.f/delta_[i]:0;padding_[i]=std::max(std::fabs(start[i]),std::fabs(end[i]))*0.000001f;}
    stack_.push_back({world.root,0,1,0});
}
std::optional<WorldLineSector> WorldLineIterator::NextSector(){
    while(!stack_.empty()){
        const auto node=stack_.back();stack_.pop_back();Need(node.depth<=64,"world line depth");
        if(node.source.leaf){Need(node.source.index<world_.sectors.size(),"world line leaf");return WorldLineSector{node.source.index,node.begin,node.end};}
        Need(node.source.index<world_.planes.size(),"world line plane");const auto& p=world_.planes[node.source.index];Need((p.type==0||p.type==4||p.type==8)&&std::isfinite(p.leftValue)&&std::isfinite(p.rightValue),"world line split");
        const auto axis=p.type/4;const float d=delta_[axis],first=start_[axis]+d*node.begin,last=start_[axis]+d*node.end,left=p.leftValue+padding_[axis],right=p.rightValue-padding_[axis];const auto depth=node.depth+1;
        // Reconstructing a world-space endpoint and mapping it back can
        // round past the parent interval. Keep boundary contacts rather than
        // handing the sector collision tree an inverted interval.
        const auto splitAt=[&](float parameter,float point,float plane){
            return std::clamp(parameter+(plane-point)*reciprocal_[axis],node.begin,node.end);
        };
        if(d>0){
            if(right>last)stack_.push_back({p.children[0],node.begin,node.end,depth});
            else if(left<first)stack_.push_back({p.children[1],node.begin,node.end,depth});
            else {
                const float rb=right>first?splitAt(node.begin,first,right):node.begin;
                const float le=left<last?splitAt(node.end,last,left):node.end;
                stack_.push_back({p.children[1],rb,node.end,depth});stack_.push_back({p.children[0],node.begin,le,depth});
            }
        } else {
            if(left<last)stack_.push_back({p.children[1],node.begin,node.end,depth});
            else if(right>first)stack_.push_back({p.children[0],node.begin,node.end,depth});
            else {
                const float lb=left<first?splitAt(node.begin,first,left):node.begin;
                const float re=right>last?splitAt(node.end,last,right):node.end;
                stack_.push_back({p.children[0],lb,node.end,depth});stack_.push_back({p.children[1],node.begin,re,depth});
            }
        }
        Need(stack_.size()<=65,"world line stack");
    }return {};
}
bool ForAllWorldLineIntersections(const BspWorldSource& world,const Vector3& start,const Vector3& end,const WorldLineVisitor& visitor){
    Need(bool(visitor),"world line visitor");WorldLineIterator sectors(world,start,end);
    while(const auto leaf=sectors.NextSector()){
        const auto& sector=world.sectors.at(leaf->index);if(!sector.collision)continue;const auto& tree=*sector.collision;
        LineIterator entries(tree,start,end,sectors.Padding(),leaf->begin,leaf->end);
        while(const auto range=entries.NextEntries())for(unsigned i=0;i<range->count;++i){
            const auto entry=range->start+i,index=tree.entry_map.empty()?entry:tree.entry_map.at(entry);const auto& tri=sector.triangles.at(index);
            std::array<Vector3,3> vertices;for(unsigned n=0;n<3;++n)vertices[n]=sector.vertices.at(tri.vertices[n]);
            if(const auto fraction=LineTriangleFraction(start,end,vertices))if(!visitor({leaf->index,index,*fraction}))return false;
        }
    }return true;
}
}
