#include "core/characters/monster_scene_registration.h"
#include "core/base/frame_profile.h"
#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
// Aggregate over all monsters instead of consuming a profile event per actor.
enum class MonsterSyncMetric : unsigned { pose,transform,replace,count };
void RecordMonsterSync(MonsterSyncMetric metric,double duration){
    using namespace profile;
    if(!active)return;
    static constexpr const char* names[]{"monsters.sync.pose","monsters.sync.transform","monsters.sync.replace"};
    struct Slots {std::uint64_t frame{};std::array<unsigned,static_cast<unsigned>(MonsterSyncMetric::count)> indices{};};
    static thread_local Slots slots;
    if(slots.frame!=current.id){slots.frame=current.id;slots.indices.fill(512);}
    auto& index=slots.indices[static_cast<unsigned>(metric)];
    if(index==512){
        if(current.count==current.events.size()){++current.dropped;return;}
        index=current.count++;auto& event=current.events[index];
        const std::string_view name(names[static_cast<unsigned>(metric)]);
        name.copy(event.name.data(),name.size());event.name[name.size()]=0;
        event.start_ms=Now()-current.start_ms;event.depth=0;
    }
    current.events[index].duration_ms+=duration;
}
}
struct MonsterSceneRegistration::Impl {
    SceneCollision& collision;const ObjectCollisionGeometry& geometry;std::uint32_t manager;
    Frames frames;Model model;Eligibility eligibility;bool script_enter,registered{};
    std::vector<std::uint32_t> shapes;
    // Geometry is immutable during registration. Cache only transforms already
    // accepted by SceneCollision, not eligibility (queried live on contact).
    struct PublishedPose {
        Matrix frame,model;
        bool Matches(const Matrix& f,const Matrix& m)const noexcept{
            return std::memcmp(frame.data(),f.data(),sizeof(float)*frame.size())==0 &&
                   std::memcmp(model.data(),m.data(),sizeof(float)*model.size())==0;
        }
    };
    std::vector<PublishedPose> published;
    std::vector<ObjectCollisionBounds> local_bounds;
    Impl(SceneCollision& c,const ObjectCollisionGeometry& g,std::uint32_t m,Frames f,Model x,Eligibility e,bool s)
        :collision(c),geometry(g),manager(m),frames(std::move(f)),model(std::move(x)),eligibility(std::move(e)),script_enter(s) {
        if(!m || m>std::numeric_limits<std::uint32_t>::max()-0x6d4u || !frames || !model || !eligibility)
            throw std::invalid_argument("monster collision requires live owner and geometry services");
    }
    void Unregister(){
        for(auto& shape:shapes)if(shape){collision.Remove(shape);shape=0;}
        shapes.clear();published.clear();local_bounds.clear();registered=false;
    }
};
MonsterSceneRegistration::MonsterSceneRegistration(SceneCollision& c,const ObjectCollisionGeometry& g,
    std::uint32_t m,Frames f,Model x,Eligibility e,bool s):impl_(std::make_unique<Impl>(c,g,m,std::move(f),std::move(x),std::move(e),s)){}
MonsterSceneRegistration::~MonsterSceneRegistration(){if(impl_->registered){try{impl_->Unregister();}catch(...){std::terminate();}}}
bool MonsterSceneRegistration::Registered() const noexcept{return impl_->registered;}
void MonsterSceneRegistration::Register(){
    auto& s=*impl_;if(s.registered)throw std::logic_error("monster collision already registered");
    const auto frames=s.frames();const auto model=s.model();s.shapes.assign(s.geometry.atomics.size(),0);s.registered=true;
    try{
        s.published.resize(s.shapes.size());
        s.local_bounds.resize(s.shapes.size());
        for(std::size_t i=0;i<s.geometry.atomics.size();++i){
            const auto& atomic=s.geometry.atomics[i];if(atomic.triangles.empty())continue;
            CollisionObjectProperties p;p.owner=s.manager;p.mode=1;p.callback=s.script_enter?0:s.manager+0x6d4u;
            auto triangles=TransformObjectCollision(atomic,frames,model);
            s.local_bounds[i]=LocalCollisionBounds(atomic);
            s.shapes[i]=s.collision.Add(CollisionGroup::object,triangles,p,[&s,i]{return s.eligibility(i);});
            s.published[i]={frames.at(atomic.frame),model};
        }
    }catch(...){s.Unregister();throw;}
}
void MonsterSceneRegistration::Sync(){
    auto& s=*impl_;if(!s.registered)throw std::logic_error("monster collision not registered");
    const bool profiling=profile::active;
    const auto pose_start=profiling?profile::Now():0.;
    const auto frames=s.frames();const auto model=s.model();
    if(profiling)RecordMonsterSync(MonsterSyncMetric::pose,profile::Now()-pose_start);
    for(std::size_t i=0;i<s.shapes.size();++i)if(s.shapes[i]){
        const auto& frame=frames.at(s.geometry.atomics[i].frame);
        if(s.published[i].Matches(frame,model)){
            s.collision.RequireReplaceable(s.shapes[i]);
            continue;
        }
        const auto transform_start=profiling?profile::Now():0.;
        const auto bounds=TransformCollisionBounds(s.local_bounds[i],frame,model);
        if(profiling)RecordMonsterSync(MonsterSyncMetric::transform,profile::Now()-transform_start);
        const auto replace_start=profiling?profile::Now():0.;
        // Registration borrows immutable geometry until Unregister. Never
        // sample live animation from a later collision callback.
        s.collision.ReplaceDeferred(s.shapes[i],bounds,[atomic=&s.geometry.atomics[i],frame,model]{
            return TransformCollisionPose(*atomic,frame,model);
        });
        s.published[i]={frame,model};
        if(profiling)RecordMonsterSync(MonsterSyncMetric::replace,profile::Now()-replace_start);
    }
}
void MonsterSceneRegistration::Unregister(){impl_->Unregister();}
}
