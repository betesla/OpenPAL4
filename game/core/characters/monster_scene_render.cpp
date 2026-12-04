#include "core/characters/monster_scene_render.h"
#include "core/characters/monster_scene_runtime.h"
#include "core/characters/monster_scene_graphics.h"
#include <stdexcept>
namespace pal4::portable {
MonsterSceneRenderServices::MonsterSceneRenderServices(MonsterSceneRuntime& scene,MonsterSceneGraphics& graphics,
    std::uint32_t camera,const Matrix& projection,std::array<float,3> eye,const ActorRenderOptions& options)
    :scene_(scene),graphics_(graphics),camera_(camera),projection_(projection),eye_(eye),options_(options){
    if(!camera || !scene.ActorsBound() || !graphics.UsesInstances(scene.Monsters()))
        throw std::invalid_argument("monster render services require the same live scene and graphics");
    (void)graphics_.Device();
}
bool MonsterSceneRenderServices::FrustumTestSphere(SceneMonsterHandle handle,std::uint32_t camera,std::array<float,4> sphere){
    (void)scene_.Monsters().Model(handle);
    if(camera!=camera_)throw std::invalid_argument("foreign monster render camera");
    SphereVisibility visibility{};std::string error;
    if(!graphics_.Device().classifySphere(sphere,visibility,error))throw std::runtime_error(error);
    return visibility!=SphereVisibility::outside;
}
MonsterSceneRenderResult MonsterSceneRenderServices::Render(){return scene_.Render(camera_,*this);}
void MonsterSceneRenderServices::DrawClump(SceneMonsterHandle handle,std::uint32_t clump){
    bool found=false;
    for(std::size_t i=0;i<scene_.ActorCount();++i){auto& actor=scene_.Actor(i);if(actor.Handle()!=handle)continue;
        if(actor.State().words[5]!=clump)throw std::invalid_argument("foreign monster render clump");
        found=true;break;
    }
    if(!found)throw std::invalid_argument("monster render actor is not owned by scene");
    triangles_+=graphics_.Draw(handle,projection_,eye_,options_);++draws_;
}
}
