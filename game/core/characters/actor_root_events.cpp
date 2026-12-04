#include "core/characters/actor_root_events.h"
#include "core/resources/game_resource_manager.h"
#include "core/resources/resource_rotation_angle.h"
#include <bit>
#include <cmath>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Check(bool value,const char* message){if(!value)throw std::logic_error(message);}
struct Runtime final:pal4::IGameResourcePoseRuntime {
    const ActorRootConsumer& consume;Matrix matrix{};
    explicit Runtime(const ActorRootConsumer& value):consume(value){}
    void Frame(std::uint32_t id){Check(id==2,"foreign actor root Frame role");}
    void Apply(const ActorRootEvent& event){matrix=consume(event);}
    std::uint32_t ClumpFrame(std::uint32_t id)override{Check(id==1,"foreign actor root Clump role");return 2;}
    void FrameSetIdentity(std::uint32_t id)override{Frame(id);Apply({ActorRootOperation::identity});}
    void FrameScale(std::uint32_t id,const float* values,std::uint32_t combine)override{Frame(id);Apply({ActorRootOperation::scale,{values[0],values[1],values[2]},0,0,static_cast<ActorRootCombine>(combine)});}
    void FrameRotate(std::uint32_t id,std::uint32_t axis,float angle,std::uint32_t combine)override{
        Frame(id);const unsigned index=axis==0x84b870?0:axis==0x84b87c?1:axis==0x84b888?2:3;
        Check(index<3,"foreign actor root axis role");Apply({ActorRootOperation::rotate,{},index,angle,static_cast<ActorRootCombine>(combine)});
    }
    void FrameTranslate(std::uint32_t id,const float* values,std::uint32_t combine)override{Frame(id);Apply({ActorRootOperation::translate,{values[0],values[1],values[2]},0,0,static_cast<ActorRootCombine>(combine)});}
    void FrameUpdateObjects(std::uint32_t id)override{Frame(id);Apply({ActorRootOperation::update_objects});}
    [[noreturn]] static void Bounds(){throw std::logic_error("Frame-only actor root consumer cannot initialize resource bounds/secondary clumps");}
    std::uint32_t ObjectTransform(std::uint32_t)override{Bounds();}
    void ApplyDialogTransform(std::uint32_t,std::uint32_t,std::uint32_t)override{Bounds();}
    void TransformPoints(pal4::ResourceCorners&,std::uint32_t)override{Bounds();}
    void CalculateBBox(std::uint32_t*,const pal4::ResourceCorners&)override{Bounds();}
    std::uint32_t CalculateCameraPosition(std::uint32_t*,std::uint32_t*,std::uint32_t)override{Bounds();}
    void ProcessAtomicBounds(std::uint32_t,std::uint32_t,std::uint32_t*)override{Bounds();}
    std::uint32_t ProcessAtomicBounds2(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t*)override{Bounds();}
};
}
Matrix RebuildActorRootFrame(const ActorRootConsumer& consume,std::array<float,3> position,
                            std::array<float,3> rotation,std::array<float,3> scale,bool update){
    Check(bool(consume),"actor root consumer absent");pal4::GameResourceManager resource;resource.words[5]=1;
    for(unsigned i=0;i<3;++i){
        Check(std::isfinite(position[i])&&std::isfinite(rotation[i])&&std::isfinite(scale[i]),"nonfinite actor root pose");
        resource.words[40+i]=std::bit_cast<std::uint32_t>(pal4::NormalizeResourceRotationAngle(rotation[i]));
        resource.words[43+i]=std::bit_cast<std::uint32_t>(position[i]);resource.words[46+i]=std::bit_cast<std::uint32_t>(scale[i]);
    }
    Runtime runtime(consume);(void)resource.RebuildClumpFrame(runtime,update);return runtime.matrix;
}
}
