#include "core/base/local_float_frame.h"
#include "core/objects/object_memory.h"
#include "core/scene/gob_local_float.h"
#include <bit>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
void Require(bool value,const char* text){if(!value)throw std::logic_error(text);}
using Point=std::array<float,3>;
Point Numeric(const IGobLocalFloatMemoryRuntime::Vector3& value){return {value.x,value.y,value.z};}
}
struct LocalFloatFrame::Impl final:IGobLocalFloatFrameRuntime {
    ObjectMemory& memory;std::uint32_t object;LocalFloatFrameServices services;
    Point translation{};float rotation{};bool busy{},failed{};
    std::optional<LocalFloatActorBinding> current;
    std::optional<Matrix> modelling;
    Impl(ObjectMemory& m,std::uint32_t o,LocalFloatFrameServices s):memory(m),object(o),services(std::move(s)){
        Require(object&&services.update_machine&&services.actor_control&&services.actor&&services.update_grid&&services.update_floor,"incomplete LocalFloat frame services");
        (void)memory.ReadDword(object+0x2d0u);
    }
    std::uint32_t Allocate(std::uint32_t)override{throw std::logic_error("LocalFloat frame does not allocate object images");}
    void Free(std::uint32_t)override{throw std::logic_error("LocalFloat frame does not free object images");}
    std::uint32_t FreePathBuffer(std::uint32_t)override{throw std::logic_error("LocalFloat frame does not own path buffers");}
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(services.read_actor_word)if(const auto value=services.read_actor_word(address))return *value;
        return memory.ReadDword(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{memory.WriteDword(address,value);}
    float ReadFloat(std::uint32_t address)override{
        if(current&&address>=current->frame+0x40u&&address<=current->frame+0x48u&&address%4==0){
            Require(modelling.has_value(),"LocalFloat modelling read precedes root operation");return (*modelling)[12+(address-current->frame-0x40u)/4];
        }
        return std::bit_cast<float>(ReadWord(address));
    }
    void WriteFloat(std::uint32_t address,float value)override{WriteWord(address,std::bit_cast<std::uint32_t>(value));}
    void UpdateMachineTasks(std::uint32_t id,float seconds)override{Require(id==object,"foreign LocalFloat Machine");services.update_machine(seconds);}
    void StorePlatformDelta(const Vector3& value,float angle)override{translation=Numeric(value);rotation=angle;}
    std::uint32_t ActorControlAccess()override{return services.actor_control();}
    void Actor(std::uint32_t id)const{Require(current&&current->actor==id,"foreign LocalFloat actor");}
    void MatrixId(std::uint32_t id)const{Require(current&&id==current->frame+0x10u,"foreign LocalFloat matrix");}
    void ApplyActorTranslation(std::uint32_t id,const Vector3& delta,std::uint32_t mode)override{
        Require(mode==1&&!current,"invalid LocalFloat translation event");
        current=services.actor(id);Actor(id);
        Require(current->clump&&current->frame&&current->root&&current->query_rotation&&current->translate&&current->position&&current->rotation,"incomplete LocalFloat actor services");
        Require(ReadWord(id+0x14u)==current->clump&&ReadWord(current->clump+4u)==current->frame,"LocalFloat actor identity differs from its actual resource");
        current->translate(Numeric(delta));
    }
    void MatrixTranslate(std::uint32_t id,const Vector3& value,std::uint32_t mode)override{
        MatrixId(id);Require(mode==2,"invalid LocalFloat matrix translate mode");modelling=current->root({ActorRootOperation::matrix_translate,Numeric(value)});
    }
    void MatrixRotateY(std::uint32_t id,float angle,std::uint32_t mode)override{
        MatrixId(id);Require(mode==2,"invalid LocalFloat matrix rotate mode");modelling=current->root({ActorRootOperation::matrix_rotate,{},1,angle});
    }
    void FrameUpdateObjects(std::uint32_t id)override{Require(current&&id==current->frame,"foreign LocalFloat frame");modelling=current->root({ActorRootOperation::update_objects});}
    void MatrixQueryRotation(std::uint32_t id,float& axis_y,float& angle)override{MatrixId(id);const auto result=current->query_rotation();axis_y=result.axis[1];angle=result.degrees;}
    void SetActorPosition(std::uint32_t id,const Vector3& value)override{Actor(id);current->position(Numeric(value));}
    void SetActorTransform(std::uint32_t id,const Vector3& value,std::uint32_t mode)override{Actor(id);Require(mode==1,"invalid LocalFloat actor rotation mode");current->rotation(Numeric(value));}
    void UpdateMinimapGrid(std::uint32_t position,std::uint32_t transform)override{Require(current&&position==current->actor+0xacu&&transform==current->actor+0xa0u,"foreign LocalFloat grid owner");services.update_grid(position,transform);}
    std::uint32_t UpdateFloorAttributes()override{return services.update_floor();}
};
LocalFloatFrame::LocalFloatFrame(ObjectMemory& m,std::uint32_t o,LocalFloatFrameServices s):impl_(std::make_unique<Impl>(m,o,std::move(s))){}
LocalFloatFrame::~LocalFloatFrame()=default;
std::uint32_t LocalFloatFrame::Advance(float seconds){
    auto& s=*impl_;Require(!s.busy&&!s.failed,"LocalFloat frame is reentrant or failed");Require(std::isfinite(seconds)&&seconds>=0,"invalid LocalFloat frame time");s.busy=true;
    struct Guard{Impl& owner;~Guard(){owner.current.reset();owner.modelling.reset();owner.busy=false;}} guard{s};
    try{return GobLocalFloat::UpdateMachineAndActor(s.object,seconds,s);}catch(...){s.failed=true;throw;}
}
std::array<float,3> LocalFloatFrame::Translation()const{return impl_->translation;}
float LocalFloatFrame::Rotation()const{return impl_->rotation;}
bool LocalFloatFrame::Failed()const{return impl_->failed;}
}
