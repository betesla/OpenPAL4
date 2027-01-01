#pragma once
#include "core/mods/navigation.h"
#include <cmath>
#include <map>
#include <queue>

namespace pal4::mods::navigation {
inline float distance(const Point& a,const Point& b){return std::hypot(a[0]-b[0],a[2]-b[2]);}
// An incremental, bounded ground search. Search never dispatches a player's
// movement or an EVF. Probe rejects clipped capsules and absent floor.
class LocalPath {
    using Cell=std::pair<int,int>;
    struct Node {Point p;float cost;Cell parent;bool closed{};};
    struct Candidate {
        float estimate;
        Cell cell;
        bool operator<(const Candidate& other)const{return estimate>other.estimate;}
    };
    std::map<Cell,Node> nodes;
    std::priority_queue<Candidate> queue;
    Point start,goal;
    float size;
    unsigned expanded{};
public:
    enum class Status { waiting, found, blocked };
    LocalPath(Point from,Point to,float cell):start(from),goal(to),size(std::clamp(cell,4.f,64.f)){
        nodes.emplace(Cell{},Node{from,0,{}});
        queue.push({0,{}});
    }
    template<class Probe>
    Status tick(Probe probe,std::vector<Point>& reversed,unsigned budget=24){
        while(budget && !queue.empty() && expanded<768){
            const auto key=queue.top().cell;
            queue.pop();
            auto& here=nodes.at(key);
            if(here.closed)continue;
            here.closed=true;
            ++expanded;
            --budget;
            if(distance(here.p,goal)<size*1.5f){
                auto reached=probe(here.p,goal);
                if(reached && std::abs((*reached)[1]-goal[1])<=size){
                    reversed={*reached};
                    for(auto k=key;k!=Cell{};k=nodes.at(k).parent)reversed.push_back(nodes.at(k).p);
                    return Status::found;
                }
            }
            for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
                if(!dx && !dz)continue;
                Cell next{key.first+dx,key.second+dz};
                const auto found=nodes.find(next);
                const auto cost=here.cost+size*(dx && dz?1.41421356f:1.f);
                if(found!=nodes.end() && (found->second.closed || found->second.cost<=cost))continue;
                Point wish{start[0]+next.first*size,here.p[1],start[2]+next.second*size};
                if(auto p=probe(here.p,wish)){
                    nodes.insert_or_assign(next,Node{*p,cost,key});
                    queue.push({cost+distance(*p,goal),next});
                }
            }
        }
        return queue.empty() || expanded>=768 ? Status::blocked:Status::waiting;
    }
};
}
