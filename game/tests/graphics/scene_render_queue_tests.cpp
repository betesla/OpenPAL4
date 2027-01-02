#include "core/effects/scene_render_queue.h"
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
template<class F>void Reject(F operation){bool rejected=false;try{operation();}catch(const std::logic_error&){rejected=true;}Check(rejected,"invalid queue operation accepted");}
unsigned runs{};
void Run(const std::function<void()>& draws){++runs;draws();}
struct Snapshot {
    std::vector<int>& output;
    std::vector<int> parts;
    void Draw(std::size_t index)const{
        const auto part=parts.at(index);
        if(part<0)throw std::runtime_error("indexed draw failure");
        output.push_back(part);
    }
};
}
int main()try{
    using pal4::portable::SceneRenderQueue;
    SceneRenderQueue queue;queue.Flush();Check(queue.Empty(),"empty flush changed queue");
    auto owner=std::make_shared<int>(7);std::weak_ptr<int> lease=owner;queue.KeepAlive(owner);owner.reset();
    std::vector<int> drawn;
    queue.Enqueue(3,[&]{drawn.push_back(0);});queue.Enqueue(1,[&]{drawn.push_back(1);});queue.Enqueue(2,[&]{drawn.push_back(2);});
    queue.Flush();Check(drawn==std::vector<int>{0,2,1} && queue.Empty(),"original distance order or drain differs");
    Check(!lease.expired(),"flush retired frame device lease before caller capture/present");
    queue.Clear();Check(lease.expired(),"frame clear retained device lease");
    Reject([&]{queue.Enqueue(-1,[]{});});Reject([&]{queue.Enqueue(std::numeric_limits<float>::quiet_NaN(),[]{});});
    Reject([&]{queue.Enqueue(1,{});});Check(queue.Empty(),"rejected submission changed queue");
    bool guarded=false;
    queue.Enqueue(1,[&]{Reject([&]{queue.Flush();});Reject([&]{queue.Clear();});Reject([&]{queue.Enqueue(2,[]{});});guarded=true;});
    queue.Flush();Check(guarded && queue.Empty(),"reentrant callback guard failed");
    bool later=false,failed=false;
    queue.Enqueue(2,[]{throw std::runtime_error("draw failure");});queue.Enqueue(1,[&]{later=true;});
    try{queue.Flush();}catch(const std::runtime_error&){failed=true;}
    Check(failed && !later && queue.Empty(),"failed flush replayed or retained pending commands");
    queue.Enqueue(1,[&]{later=true;});queue.Flush();Check(later,"failed flush left queue unusable");
    drawn.clear();
    auto snapshot=std::make_shared<Snapshot>(Snapshot{drawn,{}});
    std::weak_ptr<Snapshot> weak=snapshot;
    Reject([&]{queue.EnqueueIndexed(1,std::shared_ptr<Snapshot>{},0);});
    Reject([&]{queue.EnqueueIndexed(-1,snapshot,0);});
    std::vector<pal4::portable::GeometryQueueEntry> entries;
    for(unsigned i=0;i<845;++i){
        const float distance=float(i%17);entries.push_back({i,distance});
        if(i%3){
            snapshot->parts.push_back(int(i));
            queue.EnqueueIndexed(distance,snapshot,snapshot->parts.size()-1,Run);
        }else queue.Enqueue(distance,[&,i]{
            Check(queue.Empty()&&!weak.expired(),"indexed snapshot retired before drain");
            drawn.push_back(int(i));
        },Run);
    }
    snapshot.reset();queue.Flush();
    const auto order=pal4::portable::OriginalGeometryQueueOrder(entries);
    Check(runs==1 && weak.expired() && drawn==std::vector<int>(order.begin(),order.end()),
          "mixed indexed queue changed scope, ordering or lifetime");
    snapshot=std::make_shared<Snapshot>(Snapshot{drawn,{-1,99}});weak=snapshot;
    queue.EnqueueIndexed(2,snapshot,0);queue.EnqueueIndexed(1,snapshot,1);
    snapshot.reset();failed=false;
    try{queue.Flush();}catch(const std::runtime_error&){failed=true;}
    Check(failed&&weak.expired()&&queue.Empty()&&drawn.size()==845,"indexed failure retained or replayed draws");
    snapshot=std::make_shared<Snapshot>(Snapshot{drawn,{99}});weak=snapshot;
    queue.EnqueueIndexed(1,snapshot,0);snapshot.reset();queue.Clear();
    Check(weak.expired()&&queue.Empty()&&drawn.size()==845,"clear retained indexed draw");
    std::cout<<"original queue order, frame leases, invalid/reentrant input and exception retirement passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
