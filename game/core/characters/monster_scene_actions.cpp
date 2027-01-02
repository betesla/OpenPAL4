#include "core/characters/monster_scene_actions.h"
#include "core/characters/monster_action_dispatcher.h"
#include "core/math/game_vector_math.h"

#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
MonsterSceneActionInteraction::MonsterSceneActionInteraction(MonsterSceneRuntime& scene,const CollisionMesh& collision,std::function<double(std::uint32_t)> target_height)
    :scene_(scene),collision_(collision),target_height_(std::move(target_height)) {
    if(!target_height_)throw std::invalid_argument("monster group action requires retained target height");
}
MonsterSceneActor& MonsterSceneActionInteraction::Actor(std::uint32_t token){
    for(std::size_t i=0;i<scene_.ActorCount();++i)if(scene_.Actor(i).ManagerToken()==token)return scene_.Actor(i);
    throw std::invalid_argument("monster group action actor is not owned");
}
MonsterInteractionObject MonsterSceneActionInteraction::Candidate(std::uint32_t token){
    auto& actor=Actor(token);auto& state=actor.State();MonsterInteractionObject value;
    for(unsigned i=0;i<3;++i){value.position[i]=std::bit_cast<float>(state.words[0xac/4+i]);value.collision_position[i]=std::bit_cast<float>(state.words[0xe0/4+i]);
        if(!std::isfinite(value.position[i]) || !std::isfinite(value.collision_position[i]))throw std::logic_error("invalid monster group action position");}
    return value;
}
MonsterInteractionContext MonsterSceneActionInteraction::Context(std::uint32_t token){
    auto& actor=Actor(token);context_=&actor;MonsterInteractionContext value;static_cast<MonsterInteractionObject&>(value)=Candidate(token);
    value.target_address=actor.State().words[0x6e4/4];value.source_address=actor.State().words[0x654/4];return value;
}
double MonsterSceneActionInteraction::TargetDoubleProperty(std::uint32_t token){
    if(!token)throw std::invalid_argument("monster group target is null");
    const auto height=target_height_(token);
    if(!std::isfinite(height) || height<0)throw std::logic_error("invalid monster group target height");
    return height;
}
double MonsterSceneActionInteraction::PlanarDistance(float dx,float dz){
    static const auto math=[]{GameMathTables value;(void)value.CalculateSquareRootTable();return value;}();
    return GameVectorMath::ApproximateMagnitude({dx,0,dz},math);
}
float MonsterSceneActionInteraction::InteractionRadius(std::uint32_t source){
    if(!context_ || !source || context_->State().words[0x654/4]!=source)throw std::invalid_argument("monster group source is not owned");
    const auto value=std::bit_cast<float>(scene_.Monsters().Source(context_->Handle()).fields[2]);
    if(!std::isfinite(value))throw std::logic_error("invalid monster group radius");
    return value;
}
std::uint32_t MonsterSceneActionInteraction::CollisionClump(){return collision_.wall.empty()?0u:1u;}
bool MonsterSceneActionInteraction::CollisionBlocked(const std::array<float,6>& p,std::uint32_t clump){
    if(clump!=CollisionClump())throw std::logic_error("monster group collision source changed");
    return clump && SegmentBlocked(collision_,{p[0],p[1],p[2]},{p[3],p[4],p[5]});
}
void MonsterSceneActionInteraction::EnterPursuit(std::uint32_t actor,std::uint32_t target){(void)Actor(actor).EnterPursuit(target);}
namespace {
class Dispatch final : public IMonsterActionDispatchRuntime {
public:
    Dispatch(MonsterSceneRuntime& scene, IMonsterObjectInteractionRuntime& interaction,
             std::uint32_t manager)
        : scene_(scene), interaction_(interaction), manager_(manager) {}

    std::uint32_t ManagerInstance() override { return manager_; }
    std::uint32_t IterateAndCallback(std::uint32_t instance, std::uint32_t callback,
                                     std::uint32_t context) override {
        if (instance != manager_ || context != manager_ ||
            callback != MonsterActionDispatcher::kObjectInteractionCallback)
            throw std::invalid_argument("monster scene action dispatch arguments");
        auto& instances = scene_.Monsters();
        for (const auto index : instances.OriginalTraversalOrder()) {
            const auto handle = instances.Handle(index);
            MonsterSceneActor* found = nullptr;
            for (std::size_t i = 0; i < scene_.ActorCount(); ++i) {
                auto& actor = scene_.Actor(i);
                if (actor.Handle() == handle) { found = &actor; break; }
            }
            if (!found || !found->ManagerToken())
                throw std::logic_error("monster scene action actor is not bound");
            if (!MonsterObjectInteractionCallback::Process(
                    found->ManagerToken(), context, interaction_)) return 0;
        }
        // The caller discards the native tree cursor return value.
        return manager_;
    }
private:
    MonsterSceneRuntime& scene_;
    IMonsterObjectInteractionRuntime& interaction_;
    std::uint32_t manager_;
};
}

MonsterSceneActions::MonsterSceneActions(MonsterSceneRuntime& scene,
                                         IMonsterObjectInteractionRuntime& interaction)
    : scene_(scene), interaction_(interaction) {}

void MonsterSceneActions::ProcessActionWithScript(std::uint32_t manager) {
    if (!manager || !scene_.ActorsBound())
        throw std::logic_error("monster scene action requires bound actors");
    bool owned = false;
    for (std::size_t i = 0; i < scene_.ActorCount(); ++i)
        owned |= scene_.Actor(i).ManagerToken() == manager;
    if (!owned) throw std::invalid_argument("monster scene action manager is not owned");
    Dispatch dispatch(scene_, interaction_, manager);
    (void)MonsterActionDispatcher::Process(manager, dispatch);
}

void MonsterSceneActions::ClearHistoryRecord(std::uint32_t manager,std::uint32_t record) {
    if (!manager || !record || !scene_.ActorsBound())
        throw std::invalid_argument("monster scene history record is not bound");
    for (std::size_t i = 0; i < scene_.ActorCount(); ++i)
        if (scene_.Actor(i).ManagerToken()==manager) {
            if(scene_.Actor(i).Encounter().ReleaseHistoryRecord(record)) return;
            break;
        }
    throw std::invalid_argument("monster scene history record is not owned");
}
} // namespace pal4::portable
