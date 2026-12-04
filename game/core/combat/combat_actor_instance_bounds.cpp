#include "core/combat/combat_actor_instance_bounds.h"
#include "core/compat/rw_math_compat.h"
#include "core/effects/atomic_bounding_box_builder.h"
#include "core/effects/atomic_position_updater.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Need(bool v,const char* text){if(!v)throw std::logic_error(text);}
Matrix Numeric(const ActorMatrixState& input){Matrix out{};unsigned i{};for(unsigned c:{0u,4u,8u,12u})for(unsigned r=0;r<3;++r)out[c+r]=std::bit_cast<float>(input.components[i++]);out[15]=1;return out;}
}
struct CombatActorInstanceBounds::Impl final:IAtomicBoxTransformRuntime,IAtomicPositionRuntime,IAtomicBoundsInitRuntime {
    static constexpr std::uint32_t record=0x1000u,clump=0x2000u,frame=0x3000u,transform=0x4000u;
    std::shared_ptr<ActorRenderer> actor;std::array<std::uint32_t,20> words{};
    std::optional<ActorResourceBounds> initial_bounds;bool busy{};
    explicit Impl(std::shared_ptr<ActorRenderer> source):actor(std::move(source)){
        Need(bool(actor),"Combat ActorInstance bounds require an actual renderer");
        (void)AtomicBoundingBoxBuilder::InitializeClumpBounds(record,clump,*this);
    }
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==clump+4u)return frame;
        Need(address>=record && address<record+80u && !(address%4u),"foreign Combat instance bounds word");return words[(address-record)/4u];
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{
        Need(address>=record && address<record+80u && !(address%4u),"foreign Combat instance bounds write");words[(address-record)/4u]=value;
    }
    std::uint32_t GetObjectTransform(std::uint32_t value)override{Need(value==frame,"foreign Combat instance frame");return transform;}
    void TransformCorners(AtomicBoxCorners& corners,std::uint32_t value)override{
        Need(value==transform,"foreign Combat instance transform");const auto matrix=Numeric(actor->ResourceRootTransform());
        for(unsigned i=0;i<8;++i){const auto point=rw_math::TransformPoint(matrix,{corners[i*3],corners[i*3+1],corners[i*3+2]});
            for(unsigned j=0;j<3;++j)corners[i*3+j]=point[j];}
    }
    std::uint32_t CalculateBox(std::uint32_t destination,const AtomicBoxCorners& corners)override{
        Need(destination==record+24u,"foreign Combat instance box");std::array<std::array<float,3>,8> points{};
        for(unsigned i=0;i<8;++i)for(unsigned j=0;j<3;++j)points[i][j]=corners[i*3+j];
        const auto box=actor->ResourceBoxFromPoints(points);
        for(unsigned i=0;i<3;++i){WriteWord(destination+i*4u,std::bit_cast<std::uint32_t>(box.maximum[i]));WriteWord(destination+12u+i*4u,std::bit_cast<std::uint32_t>(box.minimum[i]));}
        return destination;
    }
    void CalculatePosition(std::uint32_t destination,std::uint32_t source,std::uint32_t value)override{
        Need(destination==record+64u && source==record+48u && value==transform,"foreign Combat instance sphere");
        const auto matrix=Numeric(actor->ResourceRootTransform());
        const auto point=rw_math::TransformPoint(matrix,{std::bit_cast<float>(ReadWord(source)),std::bit_cast<float>(ReadWord(source+4u)),std::bit_cast<float>(ReadWord(source+8u))});
        for(unsigned i=0;i<3;++i)WriteWord(destination+i*4u,std::bit_cast<std::uint32_t>(point[i]));
    }
    std::uint32_t ForEachAtomicVertexBounds(std::uint32_t value,std::uint32_t output)override{
        Need(value==clump && output==record && !initial_bounds,"foreign Combat instance initial box");initial_bounds=actor->CalculateResourceBounds();
        for(unsigned i=0;i<3;++i){WriteWord(output+i*4u,std::bit_cast<std::uint32_t>(initial_bounds->boxes[0].maximum[i]));WriteWord(output+12u+i*4u,std::bit_cast<std::uint32_t>(initial_bounds->boxes[0].minimum[i]));}
        return value;
    }
    std::uint32_t ForEachAtomicPosition(std::uint32_t value,std::uint32_t output)override{
        Need(value==clump && output==record+48u && initial_bounds,"foreign Combat instance initial sphere");
        for(unsigned i=0;i<4;++i)WriteWord(output+i*4u,std::bit_cast<std::uint32_t>(initial_bounds->spheres[0][i]));
        initial_bounds.reset();
        return value;
    }
    void ResyncInterpolatedSphere(std::uint32_t)override{throw std::logic_error("unexpected Combat instance atomic sphere");}
    bool UseDirectTransform()override{throw std::logic_error("unexpected Combat instance direct transform");}
    void SetupTransformMatrix(AtomicMatrix&,std::uint32_t)override{throw std::logic_error("unexpected Combat instance transform setup");}
    void MultiplyMatrices(AtomicMatrix&,std::uint32_t,const AtomicMatrix&)override{throw std::logic_error("unexpected Combat instance transform multiplication");}
    void TransformSphere(AtomicSphere&,const AtomicMatrix&)override{throw std::logic_error("unexpected Combat instance sphere transform");}
    bool IsInitialSphere()override{throw std::logic_error("unexpected Combat instance sphere flag");}
    void ClearInitialSphere()override{throw std::logic_error("unexpected Combat instance sphere flag");}
    float Length(const AtomicVector3&)override{throw std::logic_error("unexpected Combat instance vector length");}
};
CombatActorInstanceBounds::CombatActorInstanceBounds(std::shared_ptr<ActorRenderer> actor):impl_(std::make_unique<Impl>(std::move(actor))){}
CombatActorInstanceBounds::~CombatActorInstanceBounds()=default;
void CombatActorInstanceBounds::Update(){auto& p=*impl_;Need(!p.busy,"Combat instance bounds reentered");p.busy=true;
    struct Guard{bool& busy;~Guard(){busy=false;}} guard{p.busy};(void)AtomicBoundingBoxBuilder::UpdateBoxAndCamera(Impl::record,Impl::clump,p,p);}
std::array<std::uint32_t,20> CombatActorInstanceBounds::Snapshot()const{Need(!impl_->busy,"Combat instance bounds are updating");return impl_->words;}
}
