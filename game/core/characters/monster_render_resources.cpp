#include "core/characters/monster_scene_graphics.h"
#include <stdexcept>
namespace pal4::portable {
namespace {void Require(bool ok,const char* why){if(!ok)throw std::logic_error(why);}}
struct MonsterRenderResources::Impl {
    struct Item {SceneMonsterHandle handle;const Actor* owner;std::unique_ptr<ActorRenderer> renderer;};
    RenderBackend& backend;RenderDevice* device;bool taken{},creating{};std::vector<Item> items;
    explicit Impl(RenderBackend& b):backend(b),device(&b.device()){}
};
MonsterRenderResources::MonsterRenderResources(RenderBackend& backend):impl_(std::make_unique<Impl>(backend)){}
MonsterRenderResources::~MonsterRenderResources()=default;
ActorPoseConsumer MonsterRenderResources::CreateAnimationConsumer(SceneMonsterHandle handle,const Actor& actor){
    auto& s=*impl_;Require(!s.taken&&!s.creating&&handle.generation&&handle.index==s.items.size(),"invalid or reentrant monster resource preparation");
    Require(s.items.empty()||s.items.front().handle.generation==handle.generation,"mixed monster scene generations");
    s.creating=true;struct Guard{bool& flag;~Guard(){flag=false;}} guard{s.creating};
    auto renderer=s.backend.createActor();Require(bool(renderer),"monster preparation factory returned no renderer");
    renderer->Build(actor);auto consumer=renderer->OriginalAnimationConsumer();
    s.items.push_back({handle,&actor,std::move(renderer)});return consumer;
}
std::vector<std::unique_ptr<ActorRenderer>> MonsterRenderResources::Take(SceneMonsterInstances& actors,RenderBackend& backend){
    auto& s=*impl_;Require(!s.taken&&!s.creating,"monster resource adoption is spent or reentrant");
    s.creating=true;struct Guard{bool& flag;~Guard(){flag=false;}} guard{s.creating};
    Require(s.device==&backend.device()&&s.items.size()==actors.Size(),"monster prepared resources belong to another scene or device");
    for(std::size_t i=0;i<s.items.size();++i){const auto h=actors.Handle(i);const auto& item=s.items[i];
        Require(item.handle==h&&item.owner==&actors.Model(h)&&actors.UsesPoseConsumer(h)&&!actors.Playback(h).PoseConsumerDetached(),"monster prepared resource does not match its actual animation producer");
    }
    std::vector<std::unique_ptr<ActorRenderer>> result;result.reserve(s.items.size());
    for(auto& item:s.items)result.push_back(std::move(item.renderer));
    s.items.clear();s.taken=true;return result;
}
ActorRootConsumer MonsterRenderResources::CreateRootConsumer(SceneMonsterHandle handle,const Actor& actor){
    auto& s=*impl_;Require(!s.taken&&!s.creating&&handle.index<s.items.size(),"invalid or reentrant monster root preparation");
    auto& item=s.items[handle.index];Require(item.handle==handle&&item.owner==&actor,"monster root belongs to another prepared instance");
    return item.renderer->OriginalRootConsumer();
}
}
