#include "core/scene/scene_pass.h"
#include "core/base/frame_profile.h"
#include "core/scene/game_world_scene_pass.h"
#include "core/scene/arena_sequence_resources.h"
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
std::size_t Index(SceneQueueRole role){
    switch(role){case SceneQueueRole::primary:return 0;case SceneQueueRole::geometry:return 1;case SceneQueueRole::environment:return 2;}
    throw std::logic_error("unknown scene queue role");
}
// Bounded call-local collection view, not process addresses or SDK objects.
class SequenceView final:public IArenaSequenceRuntime {
    bool enabled_;
    std::span<const ArenaSequenceRenderList::RenderResource> resources_;
public:
    SequenceView(bool enabled,std::span<const ArenaSequenceRenderList::RenderResource> resources):enabled_(enabled),resources_(resources){}
    std::uint8_t ReadByte(std::uint32_t address)override{if(address!=1)throw std::logic_error("foreign sequence flag");return enabled_;}
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==1+24)return 256;
        if(address==1+28)return 256+static_cast<std::uint32_t>(resources_.size())*4;
        if(address>=256&&(address-256)%4==0&&(address-256)/4<resources_.size())return 1+(address-256)/4;
        throw std::logic_error("foreign sequence collection read");
    }
    std::uint32_t Call(ArenaSequenceCall operation,std::initializer_list<std::uint32_t> args)override{
        if(operation!=ArenaSequenceCall::RenderClump||args.size()!=2)throw std::logic_error("unbound sequence resource operation");
        const auto resource=*args.begin(),camera=*(args.begin()+1);
        if(!resource||resource>resources_.size())throw std::logic_error("foreign sequence resource");
        resources_[resource-1](camera);return 0;
    }
    void WriteByte(std::uint32_t,std::uint8_t)override{throw std::logic_error("sequence render cannot write state");}
    void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("sequence render cannot write state");}
    std::uint32_t Allocate(std::uint32_t)override{throw std::logic_error("sequence render cannot allocate resources");}
    std::uint32_t Free(std::uint32_t)override{throw std::logic_error("sequence render cannot free resources");}
};
class Pass final:public IGameWorldScenePassRuntime {
    const ChapterScenePass& services_;
    SceneFrameQueues& queues_;
    static constexpr std::uint32_t world=0x1000,sky=1,water=2;
public:
    Pass(const ChapterScenePass& services,SceneFrameQueues& queues):services_(services),queues_(queues){}
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==world+48)return services_.world_loaded;
        if(address==world+132)return services_.sky?sky:0;
        if(address==world+112)return services_.water?water:0;
        throw std::logic_error("foreign scene pass resource role");
    }
    std::uint32_t Call(GameWorldScenePassOperation operation,std::uint32_t first,std::uint32_t second)override{
        switch(operation){
        case GameWorldScenePassOperation::RenderClump:
            if(second)break;
            if(first==sky&&services_.sky){profile::Scope timing("scene.pass.sky");services_.sky();return first;}
            if(first==water&&services_.water){profile::Scope timing("scene.pass.water");services_.water();return first;}
            break;
        case GameWorldScenePassOperation::UpdateArenaCache:
            if(first!=world+448||second!=services_.camera)break;
            {profile::Scope timing("scene.pass.sequence");services_.sequence.Render(second);}return first;
        case GameWorldScenePassOperation::SortGeometry:
            if(second)break;
            if(first==world+268){profile::Scope timing("scene.pass.primary_queue");queues_.Get(SceneQueueRole::primary).Flush();}
            else if(first==world+300){profile::Scope timing("scene.pass.geometry_queue");queues_.Get(SceneQueueRole::geometry).Flush();}
            else if(first==world+284){profile::Scope timing("scene.pass.environment_queue");queues_.Get(SceneQueueRole::environment).Flush();}
            else break;
            // The native bookkeeping return can contain an array address;
            // this frame caller discards it. Do not fabricate a portable pointer.
            return 0;
        }
        throw std::logic_error("unbound scene pass operation");
    }
    void Render(){(void)GameWorldScenePass::Process(world,services_.camera,*this);}
};
}
SceneRenderQueue& SceneFrameQueues::Get(SceneQueueRole role){return queues_[Index(role)];}
bool SceneFrameQueues::Empty()const{for(const auto& queue:queues_)if(!queue.Empty())return false;return true;}
void SceneFrameQueues::Clear(){for(auto& queue:queues_)queue.Clear();}
ArenaSequenceRenderList::ArenaSequenceRenderList(bool enabled,std::vector<RenderResource> resources):enabled_(enabled),resources_(std::move(resources)){
    if(resources_.size()>1000000)throw std::invalid_argument("sequence render resource limit");
    for(const auto& resource:resources_)if(!resource)throw std::invalid_argument("sequence render requires actual resources");
}
void ArenaSequenceRenderList::Render(std::uint32_t camera)const{
    if(!camera)throw std::invalid_argument("sequence render requires a camera");
    SequenceView view(enabled_,resources_);ArenaSequenceResources::Render(1,camera,view);
}
void RenderChapterScenePass(const ChapterScenePass& services,SceneFrameQueues& queues){
    if(!services.camera)throw std::invalid_argument("scene pass requires a camera");
    Pass(services,queues).Render();
}
}
