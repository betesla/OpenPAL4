#include "core/combat/combat_model_lifecycle.h"
#include "core/scene/game_world_material_operations.h"
#include <stdexcept>

namespace pal4::portable {
void ApplyCombatModelMaterial(Actor& actor,std::uint32_t packed){
    if(!actor.render_bindings)throw std::logic_error("Combat model lacks original material mappings");
    auto& b=*actor.render_bindings;
    if(b.geometry_flags.size()!=b.geometry_materials.size() || b.draws.size()!=actor.mesh.draws.size())
        throw std::logic_error("Combat model lacks original geometry flags or draw mappings");
    for(const auto& atomic:b.atomics)if(atomic.geometry>=b.geometry_materials.size())
        throw std::logic_error("invalid Combat atomic geometry");
    for(const auto& geometry:b.geometry_materials)for(const auto material:geometry)
        if(material>=b.materials.size())throw std::logic_error("invalid Combat geometry material");
    for(const auto& draw:b.draws){
        if(draw.atomic>=b.atomics.size())throw std::logic_error("invalid Combat draw atomic");
        const auto geometry=b.atomics[draw.atomic].geometry;
        if(draw.material_slot>=b.geometry_materials[geometry].size())throw std::logic_error("invalid Combat draw material");
    }
    class Material final:public IGameWorldMaterialFlagRuntime {
    public:
        ActorRenderBindings& b;
        explicit Material(ActorRenderBindings& value):b(value){}
        std::uint32_t GeometryOfAtomic(std::uint32_t a) override{return b.atomics.at(a-1).geometry+1;}
        std::uint32_t GeometryFlags(std::uint32_t g) override{return b.geometry_flags.at(g-1);}
        void SetGeometryFlags(std::uint32_t g,std::uint32_t value) override{b.geometry_flags.at(g-1)=value;}
        std::int32_t MaterialCount(std::uint32_t g) override{return static_cast<std::int32_t>(b.geometry_materials.at(g-1).size());}
        std::uint32_t MaterialAt(std::uint32_t g,std::int32_t i) override{return b.geometry_materials.at(g-1).at(i)+1;}
        void SetMaterialFlags(std::uint32_t m,std::uint32_t value) override{
            auto& color=b.materials.at(m-1);for(unsigned i=0;i<4;++i)color[i]=static_cast<std::uint8_t>(value>>(8*i));
        }
        std::uint32_t ForAllClumpAtomics(std::uint32_t clump,std::uint32_t value) override{
            if(clump!=1)throw std::logic_error("invalid Combat clump token");
            for(std::size_t i=0;i<b.atomics.size();++i)
                (void)GameWorldMaterialOperations::SetAtomicFlags(static_cast<std::uint32_t>(i+1),value,*this);
            return clump;
        }
    } runtime(b);
    (void)GameWorldMaterialOperations::SetClumpFlags(1,packed,runtime);
    for(std::size_t i=0;i<b.draws.size();++i){
        const auto& mapping=b.draws[i];const auto geometry=b.atomics[mapping.atomic].geometry;
        const auto& color=b.materials[b.geometry_materials[geometry][mapping.material_slot]];
        for(unsigned channel=0;channel<4;++channel)actor.mesh.draws[i].color[channel]=color[channel]/255.f;
    }
}
namespace {
class EmptyCamera final:public ICameraRenderCleanupRuntime {
    [[noreturn]] static void Unexpected(){throw std::logic_error("Combat camera resource requires an owner");}
public:
    void DetachTextureRaster(std::uint32_t) override{Unexpected();}
    void DestroyTexture(std::uint32_t) override{Unexpected();}
    void DestroyPipeline(std::uint32_t) override{Unexpected();}
    std::uint32_t GetCameraWorld(std::uint32_t) override{Unexpected();}
    void RemoveFromWorld(std::uint32_t,std::uint32_t) override{Unexpected();}
    void DestroyCamera(std::uint32_t) override{Unexpected();}
    std::uint32_t DestroyRaster(std::uint32_t) override{Unexpected();}
};
}
std::uint32_t CombatModelCamera::Cleanup(){
    if(state_.texture || state_.first_pipeline || state_.second_pipeline || state_.camera ||
       state_.auxiliary_camera || state_.primary_raster || state_.stereo_raster || state_.effects_raster)
        throw std::logic_error("Combat camera resources are not bound");
    EmptyCamera runtime;return CameraRenderObject::Cleanup(state_,runtime);
}
std::uint32_t CombatModelCamera::Disable(){
    if(!width_ || !height_)return 0;
    enabled_=0;(void)Cleanup();return 0;
}
}
