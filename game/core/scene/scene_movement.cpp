#include "core/scene/scene_movement.h"
#include "core/scene/scene_collision.h"
#include "core/characters/movement_secondary_helpers.h"
#include "core/objects/object_collision.h"
#include "core/characters/pal_movement_adapter.h"
#include "core/resources/config_composite_collision.h"
#include "core/scene/collision_triangle_containment.h"
#include <cmath>
#include <bit>
#include <stdexcept>
namespace pal4::portable {
namespace {
class StaticFloorQuery {
public:
    explicit StaticFloorQuery(std::span<const CollisionTriangle> triangles):triangles_(triangles) {
        bases_.reserve(triangles.size());
        for(const auto& triangle:triangles)
            bases_.push_back(pal4::CollisionTriangleContainment::PrepareLineTriangle(direction_,triangle.points));
    }

    std::optional<FloorHit> Find(Point3 position,float above,float below) const {
        (void)FindFloorFromAbove({},position,above,below); // Original query validation.
        if(above==0 && below==0)return {};
        std::optional<FloorHit> result;
        for(std::size_t i=0;i<triangles_.size();++i){
            Point3 hit{};
            if(!pal4::CollisionTriangleContainment::IntersectPreparedLineTriangle(
                position,direction_,triangles_[i].points,bases_[i],&hit))continue;
            const float difference=hit[1]-position[1];
            if(difference>above || -difference>below)continue;
            if(!result || hit[1]>result->position[1])result=FloorHit{hit,static_cast<std::uint32_t>(i)};
        }
        return result;
    }
private:
    static constexpr Point3 direction_{0,-1,0};
    std::span<const CollisionTriangle> triangles_;
    std::vector<pal4::CollisionTriangleContainment::LineBasis> bases_;
};
}
struct SceneMovement::Impl final:pal4::PalMovementAdapterRuntimeStub {
    std::array<std::span<const CollisionTriangle>,2> geometry;
    std::array<StaticFloorQuery,2> static_floor;
    pal4::PalMovementAdapterState state{{1,2,1,0,0}};
    Point3 position{};
    std::array<std::optional<FloorHit>,2> hits;
    MovementSecondaryHelpers* helpers{};
    bool secondary_platform{};
    SceneCollision secondary_collision;
    explicit Impl(std::span<const CollisionTriangle> first,std::span<const CollisionTriangle> second,SceneCollision::Event event)
        :geometry{first,second},static_floor{StaticFloorQuery(first),StaticFloorQuery(second)},secondary_collision(std::move(event)){}
    unsigned Index(std::uint32_t child){if(child<1 || child>2){throw std::logic_error("invalid movement child handle");}return child-1;}
    void Validate(std::uint32_t position_handle,std::uint32_t above,std::uint32_t below) {
        if(position_handle!=0x1000)throw std::logic_error("invalid movement position handle");
        // Also validates finite coordinates/ranges for empty geometry.
        (void)FindFloorFromAbove({},position,std::bit_cast<float>(above),std::bit_cast<float>(below));
    }
    std::optional<FloorHit> FindSecondary(float above,float below,bool store_fields=true){
        auto event=static_floor[1].Find(position,above,below);
        Point3 point{};
        const bool platform=helpers&&helpers->FindHighest(position,above,below,&point,store_fields,store_fields);
        const bool selected=platform&&(!event||point[1]>event->position[1]);
        if(store_fields)secondary_platform=selected;
        if(selected)return FloorHit{point,helpers->State().words[32]};
        return event;
    }
    std::uint32_t ProbeChild(std::uint32_t child,std::uint32_t flag0,std::uint32_t flag1,std::uint32_t point,std::uint32_t above,std::uint32_t below,pal4::PalMovementProbeScratch& scratch) override {
        if(flag0!=1 || flag1!=1)throw std::logic_error("invalid movement probe flags");
        Validate(point,above,below);const auto i=Index(child);
        hits[i]=i==1?FindSecondary(std::bit_cast<float>(above),std::bit_cast<float>(below)):
            static_floor[i].Find(position,std::bit_cast<float>(above),std::bit_cast<float>(below));
        if(!hits[i])return 0;
        scratch={std::bit_cast<std::uint32_t>(hits[i]->position[0]),hits[i]->position[1],std::bit_cast<std::uint32_t>(hits[i]->position[2])};return 1;
    }
    std::uint32_t CanSwitch(std::uint32_t child,std::uint32_t point,std::uint32_t above,std::uint32_t below,std::uint32_t mode) override {
        const auto i=Index(child);Validate(point,above,below);
        if(i==1&&secondary_platform)return helpers->HasCollision(position,std::bit_cast<float>(above),std::bit_cast<float>(below),mode!=0);
        return 1;
    }
    std::uint32_t UpdateChild(std::uint32_t child,std::uint32_t point,std::uint32_t above,std::uint32_t below) override {
        const auto i=Index(child);Validate(point,above,below);
        if(i==1){
            if(!FindSecondary(std::bit_cast<float>(above),std::bit_cast<float>(below)))return 0;
            if(secondary_platform)return helpers->UpdateActive(position,std::bit_cast<float>(above),std::bit_cast<float>(below));
            if(helpers)helpers->ClearActive();
        }
        return 1;
    }
    void DeactivateChild(std::uint32_t child) override {if(Index(child)==1&&helpers)helpers->ClearActive();}
    void ActivateChild(std::uint32_t child) override {(void)Index(child);}
    std::uint32_t ProbeActive(std::uint32_t child,std::uint32_t flag0,std::uint32_t flag1,const std::array<std::uint32_t,4>& args) override {
        if(flag0 || flag1 || (args[3] && args[3]!=0x1004))throw std::logic_error("invalid active movement probe flags");
        Validate(args[0],args[1],args[2]);const auto i=Index(child);
        hits[i]=i==1?FindSecondary(std::bit_cast<float>(args[1]),std::bit_cast<float>(args[2]),false):
            static_floor[i].Find(position,std::bit_cast<float>(args[1]),std::bit_cast<float>(args[2]));
        if(hits[i] && args[3]) {
            if(i==0) {
                class Hit final:public pal4::IConfigFloorClumpCollisionRuntime {
                    const FloorHit& hit_;
                public:
                    explicit Hit(const FloorHit& hit):hit_(hit){}
                    std::uint32_t ProcessClumpCollision(const pal4::CollisionSegment&,std::uint32_t clump,pal4::ConfigCollisionScratch& scratch) override {
                        if(clump!=1)throw std::logic_error("invalid primary floor clump");
                        scratch[4]=std::bit_cast<std::uint32_t>(hit_.position[1]);return 1;
                    }
                } runtime(*hits[i]);
                pal4::ConfigCompositeState floor{};floor.words[13]=1;
                (void)pal4::ConfigCompositeCollision::CheckFloorClumpIntersection(floor,position,
                    std::bit_cast<float>(args[1]),std::bit_cast<float>(args[2]),&position,nullptr,nullptr,runtime);
            } else position=hits[i]->position;
        }
        return hits[i].has_value();
    }
};
SceneMovement::SceneMovement(std::span<const CollisionTriangle> primary,std::span<const CollisionTriangle> secondary,
                             SceneCollision::Event event):impl_(std::make_unique<Impl>(primary,secondary,std::move(event))){}
SceneMovement::~SceneMovement()=default;
void SceneMovement::BindSecondaryHelpers(MovementSecondaryHelpers& helpers){
    if(impl_->helpers||ActiveChild()!=0)throw std::logic_error("secondary movement binding requires an unbound primary child");
    impl_->helpers=&helpers;
}
void SceneMovement::UnbindSecondaryHelpers(){
    if(ActiveChild()!=0)throw std::logic_error("secondary movement unbinding requires primary child");
    if(impl_->helpers)impl_->helpers->ClearActive();
    impl_->helpers=nullptr;impl_->secondary_platform=false;
}
bool SceneMovement::SelectAndUpdate(Point3 position,float above,float below) {
    impl_->position=position;
    return pal4::PalMovementAdapter::SelectAndUpdate(impl_->state,0x1000,std::bit_cast<std::uint32_t>(above),std::bit_cast<std::uint32_t>(below),1,*impl_)!=0;
}
void SceneMovement::SuppressWallStage(bool suppress){impl_->state.words[4]=suppress;}
void SceneMovement::ResolvePlayerCollision(SceneCollision& collision,std::array<float,4>& upper,
        std::array<float,4>& lower,Point3& displacement,std::uint32_t actor,bool include_wall_stage) const {
    // Original ForwardPrimary samples the EVF override before entering any
    // collision stage; callbacks during this query affect the next query.
    auto& active=ActiveChild()==0?collision:impl_->secondary_collision;
    active.Resolve(upper,lower,displacement,actor,include_wall_stage && impl_->state.words[4]==0);
}
SceneCollision& SceneMovement::SecondaryCollision(){return impl_->secondary_collision;}
std::optional<FloorHit> SceneMovement::ProbeFloor(Point3 position,float above,float below){
    auto& s=*impl_;
    s.position=position;
    if(const auto primary=s.static_floor[0].Find(position,above,below))return primary;
    return s.FindSecondary(above,below,false);
}
std::optional<FloorHit> SceneMovement::SweepFloor(Point3 start,Point3 finish){
    auto& s=*impl_;
    if(ActiveChild()==1 && s.helpers && s.secondary_platform){
        if(const auto p=s.helpers->SweepActive(start,finish))return FloorHit{*p,0u};
        return {};
    }
    return ClosestFloorSegment(s.geometry[ActiveChild()],start,finish);
}
bool SceneMovement::CheckActive(Point3 position,float above,float below) {
    impl_->position=position;
    return pal4::PalMovementAdapter::CheckActive(impl_->state,{0x1000,std::bit_cast<std::uint32_t>(above),std::bit_cast<std::uint32_t>(below),0},*impl_);
}
bool SceneMovement::CheckAndAdjust(Point3& position,float above,float below) {
    impl_->position=position;
    const bool result=pal4::PalMovementAdapter::CheckActive(impl_->state,{0x1000,std::bit_cast<std::uint32_t>(above),std::bit_cast<std::uint32_t>(below),0x1004},*impl_);
    if(result)position=impl_->position;
    return result;
}
unsigned SceneMovement::ActiveChild() const{return impl_->state.words[2]-1;}
bool SceneMovement::CheckPrimaryAndAdjust(Point3& position,float above,float below){
    // Validate even an absent primary clump at the portable boundary.
    (void)FindFloorFromAbove({},position,above,below);
    class Floor final:public pal4::IConfigFloorClumpCollisionRuntime {
        const StaticFloorQuery& floor_;
    public:
        explicit Floor(const StaticFloorQuery& floor):floor_(floor){}
        std::uint32_t ProcessClumpCollision(const pal4::CollisionSegment& segment,std::uint32_t clump,pal4::ConfigCollisionScratch& scratch) override {
            if(clump!=1 || segment.start[0]!=segment.end[0] || segment.start[2]!=segment.end[2])throw std::logic_error("invalid primary floor segment");
            const float length=segment.start[1]-segment.end[1];
            if(!std::isfinite(length) || length<0)throw std::invalid_argument("invalid primary floor extent");
            const auto hit=floor_.Find(segment.start,0,length);if(!hit)return 0;
            scratch[4]=std::bit_cast<std::uint32_t>(hit->position[1]);return 1;
        }
    } runtime(impl_->static_floor[0]);
    pal4::ConfigCompositeState state{};state.words[13]=impl_->geometry[0].empty()?0:1;
    return pal4::ConfigCompositeCollision::CheckFloorClumpIntersection(state,position,above,below,&position,nullptr,nullptr,runtime)!=0;
}
std::optional<FloorHit> SceneMovement::LastHit() const{return impl_->hits[ActiveChild()];}
std::optional<CollisionTriangle> SceneMovement::ResolveFloorTriangle(unsigned child,const FloorHit& hit,
    const std::function<const ObjectCollisionGeometry*(std::uint32_t)>& resolve) const {
    if(child>1 || child!=ActiveChild())throw std::invalid_argument("floor triangle child is not active");
    if(child==1 && impl_->secondary_platform){
        if(!impl_->helpers || !resolve)throw std::logic_error("secondary platform floor owner is unavailable");
        const auto atomic=impl_->helpers->StoredAtomic();
        if(!atomic)return {}; // Native floor attributes leave the prior color when no Atomic exists.
        const auto* geometry=resolve(atomic->clump);
        if(!geometry)throw std::logic_error("secondary platform floor geometry is unavailable");
        if(atomic->atomic>=geometry->atomics.size())throw std::out_of_range("secondary platform floor Atomic");
        if(impl_->helpers->State().words[32]==0xffffffffu){
            // Native reads the prelight pointer before indexing the triangle.
            // A model without prelight leaves the current floor color intact.
            for(const auto& triangle:geometry->atomics[atomic->atomic].triangles)
                if(triangle.rgba)throw std::logic_error("secondary platform prelight triangle is unavailable");
            return {};
        }
        if(impl_->helpers->State().words[32]!=hit.triangle)
            throw std::logic_error("secondary platform floor triangle differs from hit");
        return impl_->helpers->StoredFloorTriangle(resolve);
    }
    if(hit.triangle>=impl_->geometry[child].size())throw std::out_of_range("floor triangle index");
    return impl_->geometry[child][hit.triangle];
}
}
