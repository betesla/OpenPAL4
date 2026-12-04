#include "core/combat/combat_actor_frame_update.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_monster_model.h"
#include "core/characters/actor_instance_animation.h"
#include "core/characters/actor_manager.h"
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
struct CombatActorFrameUpdate::Impl final:IActorManagerDataServices {
    CombatActorRegistry& registry;ICombatActorFrameStage& stage;ICombatActorFrameServices& services;bool busy{};
    Impl(CombatActorRegistry& r,ICombatActorFrameStage& s,ICombatActorFrameServices& f):registry(r),stage(s),services(f){}
    void Model(std::uint32_t actor,CombatActorKind expected,float elapsed){
        auto lease=registry.Retain(actor);if(registry.Kind(actor)!=expected)throw std::invalid_argument("Combat stage actor kind differs");
        if(!services.HasModel(actor))return;
        struct Runtime final:IActorInstanceUpdateRuntime {
            enum : std::uint32_t {image=0x1000u,clump=0x2000u};
            Impl& owner;std::uint32_t actor;Runtime(Impl& p,std::uint32_t a):owner(p),actor(a){}
            std::uint32_t ReadWord(std::uint32_t a)override{if(a!=image+20u)throw std::invalid_argument("Combat instance clump field");return clump;}
            void UpdateAndRenderClump(std::uint32_t a,std::uint32_t bits)override{if(a!=image)throw std::invalid_argument("Combat resource receiver");owner.services.UpdateResource(actor,std::bit_cast<float>(bits));}
            void UpdateInterpolator(std::uint32_t a,std::uint32_t bits)override{
                if(a!=image+368u)throw std::invalid_argument("Combat animation receiver");
                const auto elapsed=std::bit_cast<float>(bits);
                if(owner.registry.Kind(actor)==CombatActorKind::player)owner.registry.Player(actor).Playback().Advance(elapsed);
                else owner.registry.Monster(actor).Playback().Advance(elapsed);
            }
            std::uint32_t UpdateBoundingBox(std::uint32_t box,std::uint32_t object)override{
                if(box!=image+524u || object!=clump)throw std::invalid_argument("Combat bounds receiver");
                owner.services.UpdateBounds(actor);return 0;
            }
        } runtime(*this,actor);
        (void)ActorInstanceAnimation::Update(Runtime::image,std::bit_cast<std::uint32_t>(elapsed),runtime);
    }
    void UpdatePlayers(float elapsed)override{stage.VisitPlayers([&](auto actor){Model(actor,CombatActorKind::player,elapsed);});services.UpdatePlayerActivities(elapsed);}
    void UpdateMonsters(float elapsed)override{stage.VisitMonsters([&](auto actor){Model(actor,CombatActorKind::monster,elapsed);});services.UpdateMonsterActivities(elapsed);}
    void UpdateTasks(float elapsed)override{services.UpdateTasks(elapsed);}
};
CombatActorFrameUpdate::CombatActorFrameUpdate(CombatActorRegistry& registry,ICombatActorFrameStage& stage,ICombatActorFrameServices& services)
    :impl_(std::make_unique<Impl>(registry,stage,services)){}
CombatActorFrameUpdate::~CombatActorFrameUpdate()=default;
void CombatActorFrameUpdate::Update(float elapsed){auto& p=*impl_;
    if(p.busy || !std::isfinite(elapsed) || elapsed<0.f)throw std::logic_error("Combat actor frame update unavailable");
    p.busy=true;struct Guard{bool& busy;~Guard(){busy=false;}} guard{p.busy};ActorManagerUpdate::UpdateData(elapsed,p);
}
}
