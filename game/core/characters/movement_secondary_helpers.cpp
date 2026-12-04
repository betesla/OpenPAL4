#include "core/characters/movement_secondary_helpers.h"
#include "core/objects/object_memory.h"
#include "core/objects/object_collision.h"
#include "core/scene/scene_object_resource.h"
#include "core/characters/pal_movement_secondary_collection.h"
#include "core/characters/pal_movement_secondary_collision.h"
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
void Require(bool condition,const char* message){if(!condition)throw std::logic_error(message);}
void Validate(const std::array<float,3>& position,float above,float below){
    for(float value:position)Require(std::isfinite(value),"non-finite secondary movement position");
    Require(std::isfinite(above)&&std::isfinite(below)&&above>=0&&below>=0,"invalid secondary movement extent");
    Require(std::isfinite(position[1]+above)&&std::isfinite(position[1]-below),"secondary movement segment overflow");
}
}
struct MovementSecondaryHelpers::Impl final:IPalMovementSecondaryCollectionRuntime,IPalMovementSecondaryCollisionRuntime {
    ObjectMemory memory;
    PalMovementSecondaryChildState state{};
    std::map<std::uint32_t,MovementSecondaryHelper> helpers;
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> atomic_ids;
    std::vector<MovementSecondaryAtomic> atomics;
    bool busy{};
    Impl(){state.words[32]=0xffffffffu;}
    struct Operation {
        Impl& owner;
        explicit Operation(Impl& o):owner(o){Require(!owner.busy,"reentrant secondary movement operation");owner.busy=true;}
        ~Operation(){owner.busy=false;}
    };
    MovementSecondaryHelper& Helper(std::uint32_t identity){return helpers.at(identity);}
    MovementSecondaryHelper& Clump(std::uint32_t clump){
        for(auto& [id,helper]:helpers)if(helper.clump==clump)return helper;
        throw std::logic_error("unregistered secondary movement Clump");
    }
    std::uint32_t ReadWord(std::uint32_t address)override{return memory.ReadDword(address);}
    void WriteWord(std::uint32_t address,std::uint32_t value)override{memory.WriteDword(address,value);}
    std::uint32_t ReadElement(std::uint32_t address)override{return ReadWord(address);}
    std::uint32_t GetClump(std::uint32_t element)override{return Helper(element).clump;}
    std::uint32_t Allocate(std::uint32_t bytes)override{return memory.Allocate(bytes);}
    void Free(std::uint32_t address)override{(void)memory.Free(address);}
    bool QueryCollisionData(std::uint32_t clump)override{return Clump(clump).resource->FrustumCollisionAllowed();}
    bool ProcessClumpCollision(const std::array<float,6>& line,std::uint32_t clump,PalMovementCollisionCandidate& candidate)override{
        const auto hit=Clump(clump).resource->IntersectLine({line[0],line[1],line[2]},{line[3],line[4],line[5]});
        if(!hit)return false;
        const auto key=std::pair{clump,hit->atomic};auto found=atomic_ids.find(key);
        if(found==atomic_ids.end()){
            Require(atomics.size()<1000000,"secondary movement Atomic identity budget");
            const auto token=static_cast<std::uint32_t>(atomics.size())+1;
            atomics.push_back({clump,hit->atomic});
            try{found=atomic_ids.emplace(key,token).first;}catch(...){atomics.pop_back();throw;}
        }
        candidate.field80=hit->triangle;candidate.field84=found->second;candidate.height=hit->point[1];return true;
    }
    double SwitchThreshold(std::uint32_t element)override{return Helper(element).threshold();}
    void Enter(std::uint32_t element)override{Helper(element).enter();}
    void Leave(std::uint32_t element)override{Helper(element).leave();}
};
MovementSecondaryHelpers::MovementSecondaryHelpers():impl_(std::make_unique<Impl>()){}
MovementSecondaryHelpers::~MovementSecondaryHelpers()=default;
bool MovementSecondaryHelpers::Add(MovementSecondaryHelper helper){
    auto& s=*impl_;Impl::Operation operation(s);
    Require(helper.identity&&helper.clump&&helper.resource&&helper.threshold&&helper.enter&&helper.leave,"incomplete secondary movement helper");
    if(auto found=s.helpers.find(helper.identity);found!=s.helpers.end()){
        Require(found->second.clump==helper.clump&&found->second.resource==helper.resource,"secondary movement helper identity reused");return false;
    }
    for(const auto& [id,existing]:s.helpers){
        Require((existing.clump==helper.clump)==(existing.resource==helper.resource),"secondary movement Clump identity reused");
    }
    Require(s.helpers.size()<8192,"secondary movement helper budget");
    const auto identity=helper.identity;s.helpers.emplace(identity,std::move(helper));
    try{if(PalMovementSecondaryChild::AddClump(s.state,identity,s))return true;}
    catch(...){s.helpers.erase(identity);throw;}
    s.helpers.erase(identity);return false;
}
bool MovementSecondaryHelpers::Remove(std::uint32_t identity){
    auto& s=*impl_;Impl::Operation operation(s);if(!s.helpers.contains(identity))return false;
    const bool removed=PalMovementSecondaryChild::RemoveClump(s.state,identity,s)!=0;
    if(removed)s.helpers.erase(identity);
    return removed;
}
bool MovementSecondaryHelpers::FindHighest(const std::array<float,3>& position,float above,float below,std::array<float,3>* output,bool store_atomic,bool store_triangle){
    auto& s=*impl_;Impl::Operation operation(s);Validate(position,above,below);
    return PalMovementSecondaryChild::FindHighestCollision(s.state,store_atomic,store_triangle,position,above,below,output,s)!=0;
}
bool MovementSecondaryHelpers::HasCollision(const std::array<float,3>& position,float above,float below,bool check_height){
    auto& s=*impl_;Impl::Operation operation(s);Validate(position,above,below);
    return PalMovementSecondaryChild::HasCollisionWithinHeight(s.state,position,above,below,check_height,s)!=0;
}
bool MovementSecondaryHelpers::UpdateActive(const std::array<float,3>& position,float above,float below){
    auto& s=*impl_;Impl::Operation operation(s);Validate(position,above,below);
    return PalMovementSecondaryChild::UpdateActiveCollision(s.state,position,above,below,s)!=0;
}
void MovementSecondaryHelpers::ClearActive(){auto& s=*impl_;Impl::Operation operation(s);(void)PalMovementSecondaryChild::ClearActiveClump(s.state,s);}
std::uint32_t MovementSecondaryHelpers::ActiveClump()const{auto& s=*impl_;Impl::Operation operation(s);return PalMovementSecondaryChild::GetActiveClump(s.state,s);}
std::optional<std::array<float,3>> MovementSecondaryHelpers::SweepActive(
    const std::array<float,3>& start,const std::array<float,3>& finish){
    const auto clump=ActiveClump();
    if(!clump)return {};
    auto& s=*impl_;Impl::Operation operation(s);
    const auto hit=s.Clump(clump).resource->IntersectLine(start,finish);
    if(!hit)return {};
    return hit->point;
}
std::size_t MovementSecondaryHelpers::Count()const noexcept{return impl_->helpers.size();}
const PalMovementSecondaryChildState& MovementSecondaryHelpers::State()const noexcept{return impl_->state;}
std::optional<MovementSecondaryAtomic> MovementSecondaryHelpers::StoredAtomic()const{
    const auto token=impl_->state.words[33];if(!token)return {};return impl_->atomics.at(token-1);
}
std::optional<CollisionTriangle> MovementSecondaryHelpers::StoredFloorTriangle(const GeometryForClump& resolve)const {
    Require(bool(resolve),"secondary floor geometry resolver is unavailable");
    const auto triangle=impl_->state.words[32];
    const auto stored=StoredAtomic();
    if(!stored || triangle==0xffffffffu)return {};
    const auto* geometry=resolve(stored->clump);
    if(!geometry)return {}; // Removed helper's prior cached sample.
    Require(stored->atomic<geometry->atomics.size(),"secondary floor Atomic is outside original geometry");
    const auto& atomic=geometry->atomics[stored->atomic];
    Require(triangle<atomic.triangles.size(),"secondary floor triangle is outside original Atomic");
    const auto& source=atomic.triangles[triangle];
    Require(source.atomic==stored->atomic && source.triangle==triangle && source.attributes_known,
        "secondary floor sample does not identify its original Atomic triangle");
    return source;
}
}
