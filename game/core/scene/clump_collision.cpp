#include "core/scene/clump_collision.h"
#include "core/objects/object_collision.h"
#include "core/scene/rw_collision_triangle.h"
#include "core/compat/rw_math_compat.h"
#include "core/scene/game_world_collision.h"
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
void Finite(const std::array<float,3>& point){for(float value:point)Require(std::isfinite(value),"non-finite Clump collision line");}
}
struct OriginalClumpCollision::Impl {
    std::vector<std::shared_ptr<const CollisionAtomicSource>> atomics;
};
OriginalClumpCollision::OriginalClumpCollision(const ObjectCollisionGeometry& source,ClumpCollisionMorphMode morph):impl_(std::make_unique<Impl>()){
    Require(morph==ClumpCollisionMorphMode::single_target||morph==ClumpCollisionMorphMode::base_target,"invalid Clump collision morph mode");
    Require(source.atomics.size()<=8192,"Clump collision Atomic budget exceeded");
    for(std::size_t i=0;i<source.atomics.size();++i){const auto& atomic=source.atomics[i].source;
        Require(atomic&&atomic->geometry,"Clump collision requires original local geometry");
        Require(atomic->atomic_count==source.atomics.size()&&atomic->stream_atomic==source.atomics.size()-1-i,"Clump collision original visitation differs");
        const auto& geometry=*atomic->geometry;
        Require(geometry.morph_target_count>=1,"Clump collision base morph target absent");
        Require(geometry.morph_target_count==1||morph==ClumpCollisionMorphMode::base_target,"Clump collision morph interpolation is not bound");
        if(geometry.tree)rw_collision::ValidateTree(*geometry.tree);
        for(const auto& triangle:geometry.triangles)for(auto vertex:triangle.vertices)
            Require(vertex<geometry.local_vertices.size(),"Clump collision source vertex absent");
        for(const auto& vertex:geometry.local_vertices)Finite(vertex);
        impl_->atomics.push_back(atomic);
    }
}
OriginalClumpCollision::~OriginalClumpCollision()=default;
std::optional<ClumpCollisionHit> OriginalClumpCollision::Closest(
    std::array<float,3> start,std::array<float,3> end,
    const ClumpCollisionMatrixReader& matrices,const ClumpCollisionObserver& observer)const{
    Finite(start);Finite(end);Require(bool(matrices),"Clump collision live matrix reader absent");
    struct Runtime final:IGameWorldCollisionRuntime {
        const Impl& source;const ClumpCollisionMatrixReader& matrices;const ClumpCollisionObserver& observer;
        Runtime(const Impl& s,const ClumpCollisionMatrixReader& m,const ClumpCollisionObserver& o):source(s),matrices(m),observer(o){}
        void ForAllWorldIntersections(std::uint32_t,const GameWorldRayBits&,std::uint32_t,GameWorldCollisionBits&)override{
            throw std::logic_error("Clump collision cannot query a world");
        }
        void ForAllClumpAtomics(std::uint32_t clump,GameWorldClumpCollisionContext& context)override{
            Require(clump==1,"foreign Clump collision owner");
            for(std::size_t i=0;i<source.atomics.size();++i)(void)GameWorldCollision::OnAtomic(static_cast<std::uint32_t>(i)+1,context,*this);
        }
        void ForAllAtomicIntersections(std::uint32_t token,GameWorldClumpCollisionContext& context)override{
            Require(token&&token<=source.atomics.size(),"foreign collision Atomic");
            const auto index=token-1;const auto& geometry=*source.atomics[index]->geometry;
            const auto ltm=matrices(index);
            for(float value:ltm.value)Require(std::isfinite(value),"non-finite collision matrix");
            Require(ltm.value[3]==0&&ltm.value[7]==0&&ltm.value[11]==0&&ltm.value[15]==1,"collision matrix is not affine");
            const auto inverse=rw_math::Inverse(ltm.value,ltm.flags);
            Require(inverse.has_value(),"Clump collision matrix inverse is non-finite or unsupported");
            std::array<float,3> first{},last{};
            for(unsigned axis=0;axis<3;++axis){first[axis]=std::bit_cast<float>(context.ray[axis]);last[axis]=std::bit_cast<float>(context.ray[axis+3]);}
            first=rw_math::TransformPoint(inverse->matrix,first);last=rw_math::TransformPoint(inverse->matrix,last);
            const auto visit=[&](std::uint32_t triangle){
                const auto& indices=geometry.triangles.at(triangle).vertices;
                const std::array<std::array<float,3>,3> vertices{geometry.local_vertices[indices[0]],geometry.local_vertices[indices[1]],geometry.local_vertices[indices[2]]};
                if(const auto fraction=rw_collision::LineTriangleFraction(first,last,vertices)){
                    if(observer)observer(index,triangle,*fraction);
                    (void)GameWorldCollision::OnAtomicIntersection(triangle+1,triangle,std::bit_cast<std::uint32_t>(*fraction),context);
                }
            };
            // The original multi-target entry uses MorphGeomForAllTriIntsecLine,
            // even when start/end are both target0. That branch visits canonical
            // triangles directly and never consults the static collision tree.
            if(geometry.morph_target_count==1&&geometry.tree){
                const auto& tree=*geometry.tree;rw_collision::LineIterator iterator(tree,first,last);
                while(const auto range=iterator.NextEntries())for(std::uint32_t entry=range->start;entry<std::uint32_t(range->start)+range->count;++entry)
                    visit(tree.entry_map.empty()?entry:tree.entry_map.at(entry));
            }else for(std::uint32_t triangle=0;triangle<geometry.triangles.size();++triangle)visit(triangle);
        }
    } runtime(*impl_,matrices,observer);
    GameWorldRayBits ray{};for(unsigned axis=0;axis<3;++axis){ray[axis]=std::bit_cast<std::uint32_t>(start[axis]);ray[axis+3]=std::bit_cast<std::uint32_t>(end[axis]);}
    GameWorldCollisionBits result{};
    if(!GameWorldCollision::ProcessClump(&ray,1,result,runtime))return {};
    ClumpCollisionHit hit{result[1]-1,result[0],std::bit_cast<float>(result[2]),{}};
    for(unsigned axis=0;axis<3;++axis)hit.point[axis]=std::bit_cast<float>(result[axis+3]);
    return hit;
}
}
