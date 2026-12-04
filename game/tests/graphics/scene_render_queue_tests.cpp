#include "core/effects/scene_render_queue.h"
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
template<class F>void Reject(F operation){bool rejected=false;try{operation();}catch(const std::logic_error&){rejected=true;}Check(rejected,"invalid queue operation accepted");}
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
    std::cout<<"original queue order, frame leases, invalid/reentrant input and exception retirement passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
