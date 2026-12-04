#include "core/session/monster_scene_owner.h"

#include <bit>
#include <stdexcept>
#include <map>
#include <limits>

namespace pal4::portable {
struct ChapterMonsterIdentities::Impl {
    struct Entry {SceneMonsterHandle handle;MonsterBehaviorManagerState* manager{};std::array<std::uint32_t,2> clump{};std::array<std::uint32_t,1> frame{};std::uint32_t manager_id{},clump_id{},frame_id{};};
    SceneMonsterInstances& instances;ObjectMemory memory;std::map<std::uint32_t,std::unique_ptr<Entry>> entries;std::uint64_t bind_count{};
    Impl(SceneMonsterInstances& value,ObjectMemoryLimits limits):instances(value),memory(limits){}
};
ChapterMonsterIdentities::ChapterMonsterIdentities(SceneMonsterInstances& instances,ObjectMemoryLimits limits):impl_(std::make_unique<Impl>(instances,limits)){}
ChapterMonsterIdentities::~ChapterMonsterIdentities(){if(!impl_->entries.empty())std::terminate();}
ObjectMemory& ChapterMonsterIdentities::Memory(){return impl_->memory;}
MonsterActorIdentity ChapterMonsterIdentities::Bind(SceneMonsterHandle handle,MonsterBehaviorManagerState& state){
    auto& s=*impl_;(void)s.instances.Model(handle);(void)s.instances.Playback(handle);
    for(const auto& [id,entry]:s.entries){(void)id;if(entry->handle==handle || entry->manager==&state)throw std::logic_error("monster identity already bound");}
    auto entry=std::make_unique<Impl::Entry>();entry->handle=handle;entry->manager=&state;
    try{
        entry->manager_id=s.memory.MapBorrowed(state.words);
        entry->frame_id=s.memory.MapBorrowed(entry->frame);
        entry->clump[1]=entry->frame_id;entry->clump_id=s.memory.MapBorrowed(entry->clump);
        const MonsterActorIdentity result{entry->manager_id,entry->clump_id};
        auto [it,inserted]=s.entries.try_emplace(result.manager);
        if(!inserted)throw std::logic_error("duplicate monster manager view");
        it->second=std::move(entry);++s.bind_count;return result;
    }catch(...){if(entry){if(entry->clump_id)s.memory.UnmapBorrowed(entry->clump_id);if(entry->frame_id)s.memory.UnmapBorrowed(entry->frame_id);if(entry->manager_id)s.memory.UnmapBorrowed(entry->manager_id);}throw;}
}
std::uint32_t ChapterMonsterIdentities::Frame(std::uint32_t clump,SceneMonsterHandle handle){
    for(auto& [id,entry]:impl_->entries){(void)id;if(entry->clump_id==clump && entry->handle==handle)return entry->frame_id;}
    throw std::logic_error("unknown monster clump view");
}
void ChapterMonsterIdentities::Unbind(std::uint32_t manager){
    auto& s=*impl_;const auto it=s.entries.find(manager);if(it==s.entries.end())throw std::logic_error("unknown monster manager view");
    auto& e=*it->second;s.memory.UnmapBorrowed(e.clump_id);s.memory.UnmapBorrowed(e.frame_id);s.memory.UnmapBorrowed(e.manager_id);s.entries.erase(it);
}
MonsterBehaviorManagerState& ChapterMonsterIdentities::Manager(std::uint32_t manager){return *impl_->entries.at(manager)->manager;}
SceneMonsterHandle ChapterMonsterIdentities::Clump(std::uint32_t clump) const {for(const auto& [id,e]:impl_->entries){(void)id;if(e->clump_id==clump)return e->handle;}throw std::logic_error("unknown monster clump view");}
SceneMonsterHandle ChapterMonsterIdentities::FrameOwner(std::uint32_t frame) const {for(const auto& [id,e]:impl_->entries){(void)id;if(e->frame_id==frame)return e->handle;}throw std::logic_error("unknown monster frame view");}
ActorPlayback& ChapterMonsterIdentities::Playback(std::uint32_t clump){return impl_->instances.Playback(Clump(clump));}
Matrix ChapterMonsterIdentities::Transform(std::uint32_t frame) const{return impl_->instances.InstanceTransform(FrameOwner(frame));}
std::size_t ChapterMonsterIdentities::Size() const{return impl_->entries.size();}
std::uint64_t ChapterMonsterIdentities::BindCount() const{return impl_->bind_count;}
bool ChapterMonsterIdentities::Uses(const SceneMonsterInstances& instances) const noexcept{return &impl_->instances==&instances;}
ChapterMonsterSceneOwner::ChapterMonsterSceneOwner(MonsterSceneRuntime& runtime,
    const ChapterMonsterSceneBindings& bindings)
    :runtime_(runtime),floor_(bindings.collision_mesh.floor),ground_(bindings.collision_mesh.floor),identities_(bindings.identity_domain),
     world_live_(std::make_shared<bool>(true)) {
    if(!bindings.scene_generation || bindings.scene_generation>std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("monster world requires a representable scene generation");
    world_token_=static_cast<std::uint32_t>(bindings.scene_generation);
    if(bindings.identity_domain && !bindings.identity_domain->Uses(runtime.Monsters()))
        throw std::invalid_argument("monster identity domain belongs to another scene");
    floor_.EnableNavigation();
    MonsterSceneActorBindings actor_bindings{bindings.actor_package,ground_,caches_,floor_,
        bindings.collision_mesh,bindings.scene_services,bindings.tokens,
        [&runtime](SceneMonsterHandle handle) {
            for(std::size_t i=0;i<runtime.ActorCount();++i) {
                auto& actor=runtime.Actor(i);
                if(actor.Handle()==handle)
                    return std::bit_cast<float>(actor.State().words[0xdc/4]);
            }
            throw std::logic_error("monster manager radius requested before actor publication");
        },[&identifiers=bindings.identifiers] {return identifiers.Next();},
        MovementCollisionQuery{world_token_,[live=std::weak_ptr<bool>(world_live_),world=&bindings.render_world](Point3 from,Point3 to) {
            const auto active=live.lock();
            if(!active || !*active)throw std::logic_error("retired monster world collision owner");
            return WorldSegmentBlocked(*world,from,to);
        }},
        [&runtime](MonsterHelperHandle helper) {return runtime.World().SecondaryObstacles(helper);},bindings.identity_domain};
    runtime_.CreateActors(actor_bindings);
    bound_=true;
}
ChapterMonsterSceneOwner::~ChapterMonsterSceneOwner() {
    if(bound_) {
        try {Close();} catch(...) {std::terminate();}
    }
}
void ChapterMonsterSceneOwner::Close() {
    if(!bound_)return;
    runtime_.CloseActors();
    if(identities_ && (identities_->Size() || identities_->Memory().AllocationCount()))
        throw std::logic_error("monster scene identity or shared storage remains after actor teardown");
    *world_live_=false;
    bound_=false;
}
std::uint32_t ChapterMonsterSceneOwner::WorldToken() const {
    if(!bound_ || !*world_live_)throw std::logic_error("monster world collision owner is not live");
    return world_token_;
}
}
