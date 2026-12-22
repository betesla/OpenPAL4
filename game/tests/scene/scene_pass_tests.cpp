#include "core/scene/scene_pass.h"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace pal4::portable;
void Check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
template<class F>void Reject(F operation){bool rejected=false;try{operation();}catch(const std::exception&){rejected=true;}Check(rejected,"invalid scene pass accepted");}
}
int main()try{
    {
        SceneRenderQueue queue;
        auto token=std::make_shared<int>(1);
        std::weak_ptr<int> pending=token;
        bool entered=false;
        queue.Enqueue(2,[&]{
            entered=queue.Empty();
            Reject([&]{queue.Clear();});
            Reject([&]{queue.Flush();});
            Reject([&]{queue.Enqueue(0,[]{});});
            throw std::runtime_error("draw failed");
        });
        queue.Enqueue(1,[token]{});
        token.reset();
        Reject([&]{queue.Flush();});
        Check(entered && queue.Empty() && pending.expired(),"failed flush retained commands or captures");
        const auto scope=+[](const std::function<void()>& body){body();};
        for(unsigned count:{2049u,1u,0u,1025u}){
            std::vector<GeometryQueueEntry> input;
            std::vector<std::uint32_t> actual;
            for(unsigned i=0;i<count;++i){
                const auto distance=float((i*17)%29);
                input.push_back({i,distance});
                queue.Enqueue(distance,[&,i]{actual.push_back(i);},i%4?scope:nullptr);
            }
            queue.Flush();
            Check(queue.Empty() && actual==OriginalGeometryQueueOrder(input),"reused queue changed draw order");
        }
    }
    SceneFrameQueues queues;std::vector<std::string> events;
    const auto event=[&](std::string name){return [&,name=std::move(name)]{events.push_back(name);};};
    queues.Get(SceneQueueRole::primary).Enqueue(2,event("primary2"));
    queues.Get(SceneQueueRole::primary).Enqueue(5,event("primary5"));
    queues.Get(SceneQueueRole::geometry).Enqueue(200,event("geometry200"));
    queues.Get(SceneQueueRole::geometry).Enqueue(200,event("geometry200b"));
    queues.Get(SceneQueueRole::environment).Enqueue(1000,event("environment1000"));
    auto lease=std::make_shared<int>(7);std::weak_ptr<int> live=lease;
    queues.Get(SceneQueueRole::environment).KeepAlive(lease);lease.reset();
    ArenaSequenceRenderList sequence(true,{[&](std::uint32_t camera){Check(camera==42,"sequence lost the real camera role");events.push_back("sequenceA");},
        [&](std::uint32_t camera){Check(camera==42,"second sequence camera differs");events.push_back("sequenceB");}});
    RenderChapterScenePass({false,42,event("sky"),event("water"),sequence},queues);
    Check(events.empty()&&!queues.Empty(),"unloaded world changed the scene pass");
    RenderChapterScenePass({true,42,event("sky"),event("water"),sequence},queues);
    Check(events==std::vector<std::string>{"sky","sequenceA","sequenceB","water","primary5","primary2","geometry200","geometry200b","environment1000"},"scene phase or per-queue ordering differs");
    Check(queues.Empty()&&!live.expired(),"scene pass drained a queue incorrectly or released its frame lease");
    queues.Clear();Check(live.expired(),"scene frame clear retained resource leases");
    events.clear();
    ArenaSequenceRenderList disabled(false,{[&](std::uint32_t){throw std::runtime_error("disabled sequence must not render");}});
    RenderChapterScenePass({true,42,{},event("water"),disabled},queues);
    Check(events==std::vector<std::string>{"water"},"disabled sequence or absent sky differs");
    events.clear();ArenaSequenceRenderList empty(true,{});
    RenderChapterScenePass({true,42,{},{},empty},queues);Check(events.empty()&&queues.Empty(),"empty enabled sequence changed queues");
    Reject([&]{ArenaSequenceRenderList invalid(true,{ArenaSequenceRenderList::RenderResource{}});});
    Reject([&]{sequence.Render(0);});
    Reject([&]{RenderChapterScenePass({true,0,{},{},sequence},queues);});
    Reject([&]{queues.Get(static_cast<SceneQueueRole>(99));});
    ArenaSequenceRenderList failed(true,{[&](std::uint32_t){events.push_back("failed-sequence");throw std::runtime_error("resource draw failure");},
        [&](std::uint32_t){events.push_back("later-sequence");}});
    queues.Get(SceneQueueRole::geometry).Enqueue(3,event("later-geometry"));
    Reject([&]{RenderChapterScenePass({true,42,event("sky"),event("water"),failed},queues);});
    Check(events==std::vector<std::string>{"sky","failed-sequence"}&&!queues.Empty(),"failed sequence continued drawing or silently discarded queues");
    // The frame owner retires failed submissions; it must not replay them.
    queues.Clear();events.clear();
    RenderChapterScenePass({true,42,{},{},empty},queues);
    Check(events.empty()&&queues.Empty(),"failed frame submissions replayed");
    std::cout<<"shared complete scene pass, sequence gating/camera, separate queue order and failure retirement passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
