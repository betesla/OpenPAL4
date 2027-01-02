// Host-only policy test. No Vulkan, libnx, game data or GPU required.
#include "../shadow_queue.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <stdexcept>
#include <utility>
#include <vector>

int main(){
    using namespace pal4::switch_game;
    assert(!queueShadows);
    ConfigureShadowQueue(true);
    assert(queueShadows);
    ShadowQueue<int,int,3> queue;
    std::vector<std::pair<int,int>> submitted;
    auto submit=[&](int command,int fence){submitted.emplace_back(command,fence);};
    auto acquire=[&](int fence){if(queue.Contains(fence))queue.Drain(submit);};
    assert(queue.Empty());
    queue.Push(1,101); // mask
    queue.Push(2,102); // downsample
    queue.Push(3,103); // two-pass filter
    assert(queue.Full());
    acquire(104); // Unrelated scene commands may still be recorded.
    assert(submitted.empty());
    acquire(102); // Compute fence reuse drains the whole dependency chain.
    assert((submitted==std::vector<std::pair<int,int>>{{1,101},{2,102},{3,103}}));
    assert(queue.Empty() && !queue.Contains(102));
    queue.Push(4,101);
    acquire(101); // Mask slot reuse also drains before fence wait/reset.
    queue.Drain(submit);
    assert(submitted.size()==4 && submitted.back()==std::make_pair(4,101));
    queue.Push(5,101);
    queue.Push(6,102);
    queue.Push(7,103);
    bool failed=false;
    try{
        queue.Drain([&](int cmd,int fence){
            if(cmd==6)throw std::runtime_error("submit failure");
            submit(cmd,fence);
        });
    }catch(const std::runtime_error&){failed=true;}
    queue.Drain(submit);
    assert(failed && queue.Empty() && submitted.size()==5 && submitted.back().first==5);
    ConfigureShadowQueue(false);
    assert(!queueShadows);
}
