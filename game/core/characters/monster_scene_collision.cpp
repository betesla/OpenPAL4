#include "core/characters/monster_scene_collision.h"
#include "core/resources/dff_collision.h"
#include <stdexcept>

namespace pal4::portable {
struct MonsterSceneCollision::Impl {
    SceneMonsterInstances& actors;SceneMonsterHandle handle;AtomicDistanceInstance& distance;
    ObjectCollisionGeometry geometry;
    MonsterSceneRegistration registration;
    static ObjectCollisionGeometry Load(ArenaSource& source,SceneMonsterInstances& actors,SceneMonsterHandle handle){
        const auto& name=actors.Source(handle).resource;
        const auto bytes=source.ReadObjectMember("gamedata\\PALActor\\"+name+"\\",name+".dff");
        if(!bytes)throw std::runtime_error("monster collision DFF is missing");
        // The scene owner supplies Atomic frame poses; retain the original DFF
        // base geometry rather than dropping skinned multi-target collision.
        // This policy is scoped to monsters: generic DFF parsing remains strict.
        // RW morph animation beyond the initial target needs its own live owner.
        auto result=ReadDffObjectCollision(*bytes,false,ObjectMorphPolicy::base_target);
        ValidateObjectCollision(result,actors.Model(handle));return result;
    }
    Impl(ArenaSource& source,SceneMonsterInstances& a,SceneMonsterHandle h,SceneCollision& collision,
         AtomicDistanceInstance& d,std::uint32_t manager,bool script_enter)
        :actors(a),handle(h),distance(d),geometry(Load(source,a,h)),
         registration(collision,geometry,manager,[this]{std::vector<Matrix> frames;
             actors.Playback(handle).SampleFrames(frames);return frames;},
             [this]{return actors.InstanceTransform(handle);},
             [this](std::size_t atomic){return distance.CollisionAllowed(atomic);},script_enter){}
};
MonsterSceneCollision::MonsterSceneCollision(ArenaSource& source,SceneMonsterInstances& actors,SceneMonsterHandle handle,
    SceneCollision& collision,AtomicDistanceInstance& distance,std::uint32_t manager,bool script_enter)
    :impl_(std::make_unique<Impl>(source,actors,handle,collision,distance,manager,script_enter)){}
MonsterSceneCollision::~MonsterSceneCollision()=default;
void MonsterSceneCollision::Register(){impl_->registration.Register();}
void MonsterSceneCollision::Sync(){impl_->registration.Sync();}
void MonsterSceneCollision::Unregister(){impl_->registration.Unregister();}
bool MonsterSceneCollision::Registered() const noexcept{return impl_->registration.Registered();}
}
