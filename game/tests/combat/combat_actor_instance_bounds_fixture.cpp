#include "core/combat/combat_actor_instance_bounds.h"
#include "core/characters/actor_root_events.h"
#include "core/effects/render_backend.h"
#include "core/compat/rw_math_compat.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
void TestCombatActorInstanceBounds(RenderBackend& backend,const Actor& source){
    auto built=backend.createActor();if(!built)throw std::logic_error("Combat bounds fixture renderer absent");
    built->Build(source);auto renderer=std::shared_ptr<ActorRenderer>(std::move(built));
    auto root=renderer->OriginalRootConsumer();const auto original=renderer->CalculateResourceBounds();
    auto check_modes=[&]{
        const auto full=renderer->CalculateResourceBounds();
        for(unsigned mode=0;mode<2;++mode){
            const auto box=renderer->CalculateResourceBox(mode);const auto sphere=renderer->CalculateResourceSphere(mode);
            for(unsigned i=0;i<3;++i)if(std::bit_cast<std::uint32_t>(box.maximum[i])!=std::bit_cast<std::uint32_t>(full.boxes[mode].maximum[i]) ||
                std::bit_cast<std::uint32_t>(box.minimum[i])!=std::bit_cast<std::uint32_t>(full.boxes[mode].minimum[i]))
                throw std::logic_error("Combat targeted box differs from actual full traversal");
            for(unsigned i=0;i<4;++i)if(std::bit_cast<std::uint32_t>(sphere[i])!=std::bit_cast<std::uint32_t>(full.spheres[mode][i]))
                throw std::logic_error("Combat targeted sphere differs from actual full traversal");
        }
    };
    check_modes();
    CombatActorInstanceBounds bounds(renderer);const auto initial=bounds.Snapshot();
    for(unsigned i=0;i<3;++i){
        if(initial[i]!=std::bit_cast<std::uint32_t>(original.boxes[0].maximum[i]) ||
           initial[3u+i]!=std::bit_cast<std::uint32_t>(original.boxes[0].minimum[i]) ||
           initial[12u+i]!=std::bit_cast<std::uint32_t>(original.spheres[0][i]))
            throw std::logic_error("Combat instance initial bounds differ from original geometry");
    }
    const auto matrix=RebuildActorRootFrame(root,{31.f,17.f,-9.f},{0.f,23.f,0.f},{1.f,1.f,1.f});
    check_modes();
    bounds.Update();const auto updated=bounds.Snapshot();
    const auto center=rw_math::TransformPoint(matrix,{original.spheres[0][0],original.spheres[0][1],original.spheres[0][2]});
    for(unsigned i=0;i<3;++i)if(updated[16u+i]!=std::bit_cast<std::uint32_t>(center[i]))
        throw std::logic_error("Combat instance transformed sphere differs from actual root");
    if(updated[19u]!=initial[15u])throw std::logic_error("Combat instance radius changed during rigid transform");
}
}
