#include "core/characters/monster_player_view.h"
#include "core/scene/world.h"
#include "core/characters/pal_actor_control.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
std::optional<std::array<float,4>> detail::MonsterPlayerBounds::Resolve(const Actor& actor){
    // ActorBindSphere's default path reads only these two arrays. Compare
    // all input bits, including signed zero, but not struct padding. Pointer
    // identity cannot detect in-place edits or allocation address reuse.
    const auto sameFrame=[](const ActorFrame& a,const ActorFrame& b){
        return a.parent==b.parent &&
            std::memcmp(a.local.data(),b.local.data(),a.local.size()*sizeof(float))==0;
    };
    const auto sameAtomic=[](const ActorAtomicSphere& a,const ActorAtomicSphere& b){
        return a.frame==b.frame && a.absent==b.absent &&
            std::memcmp(a.sphere.data(),b.sphere.data(),a.sphere.size()*sizeof(float))==0;
    };
    if(sphere_ && std::equal(frames_.begin(),frames_.end(),actor.frames.begin(),actor.frames.end(),sameFrame)
               && std::equal(atomics_.begin(),atomics_.end(),actor.atomic_spheres.begin(),actor.atomic_spheres.end(),sameAtomic))
        return sphere_;
    const auto computed=ActorBindSphere(actor);
    if(!computed)return {};
    sphere_.reset();
    try{
        frames_=actor.frames;
        atomics_=actor.atomic_spheres;
        sphere_=computed;
    }catch(const std::bad_alloc&){/* Optional storage must not reject a valid actor. */}
    return computed;
}

MonsterPlayerView::MonsterPlayerView(const PlayerRoster& players,const ActorController& controller)
    :players_(players),controller_(controller),identity_([&players](std::uint32_t index){return players.Prepared()?players.ActorIdentity(index):0u;}) {}
MonsterPlayerView::MonsterPlayerView(const PlayerRoster& players,const ActorController& controller,IdentityResolver identity)
    :players_(players),controller_(controller),identity_(std::move(identity)),external_identities_(true) {
    if(!identity_)throw std::invalid_argument("monster player identity resolver is missing");
}
std::uint32_t MonsterPlayerView::Token(std::uint32_t index) {
    return PlayerRoster::ActorIdentityValue(index);
}
bool MonsterPlayerView::EncounterProtected() const noexcept {
    return controller_.Initialized() && controller_.OriginalState().words[0x2e0u / 4u]!=0u;
}
std::array<std::uint32_t,4> MonsterPlayerView::RegisteredIdentities() const {
    std::array<std::uint32_t,4> values{};
    for(std::uint32_t i=0;i<values.size();++i){
        values[i]=identity_(i);
        if(values[i])for(std::uint32_t j=0;j<i;++j)
            if(values[j]==values[i])throw std::logic_error("duplicate monster player identity");
    }
    return values;
}
std::uint32_t MonsterPlayerView::Identity(std::uint32_t index) const {
    if(index>=4)throw std::invalid_argument("invalid monster player index");
    return RegisteredIdentities()[index];
}
std::uint32_t MonsterPlayerView::PlayerIndex(std::uint32_t token) const {
    if(!token || !players_.Prepared())throw std::invalid_argument("unknown monster target player");
    const auto values=RegisteredIdentities();
    for(std::uint32_t i=0;i<values.size();++i)if(values[i]==token)return i;
    throw std::invalid_argument("unknown monster target player");
}
MonsterProximityActor MonsterPlayerView::ControlledActor() const {
    if(!controller_.Initialized())return {};
    const auto token=controller_.OriginalState().words[1];
    if(!token && !controller_.State().actor)return {};
    if(!token || token>4 || !controller_.State().actor || *controller_.State().actor!=token-1u)
        throw std::logic_error("controlled player identity is inconsistent");
    if(!players_.Prepared())throw std::logic_error("controlled player roster is not ready");
    const auto index=*controller_.State().actor;
    const auto& player=players_.Slots().at(index);
    MonsterProximityActor result{};result.address=Identity(index);result.active=player.active;
    if(!result.active)return result;
    if(!result.address)throw std::logic_error("controlled player identity is not registered");
    if(!player.actor)throw std::logic_error("controlled player model is missing");
    const auto sphere=bounds_.Resolve(*player.actor);
    if(!sphere)throw std::logic_error("controlled player bounds are missing");
    const auto matrix=InstanceMatrix(player.position,player.rotation);
    result.position=player.position;result.half_height=(*sphere)[3];
    for(unsigned a=0;a<3;++a){
        result.collision_position[a]=matrix[a]*(*sphere)[0]+matrix[4+a]*(*sphere)[1]+matrix[8+a]*(*sphere)[2]+matrix[12+a];
        if(!std::isfinite(result.position[a]) || !std::isfinite(result.collision_position[a]))throw std::logic_error("invalid controlled player transform");
    }
    return result;
}
MonsterPursuitTarget MonsterPlayerView::Target(std::uint32_t token) const {
    const auto index=PlayerIndex(token);
    const auto& player=players_.Slots()[index];
    if(!player.active)return {};
    for(float value:player.position)if(!std::isfinite(value))throw std::logic_error("invalid monster target position");
    return {true,player.position};
}
double MonsterPlayerView::RetainedTargetDoubleHeight(std::uint32_t token) const {
    const auto& player=players_.Slots()[PlayerIndex(token)];
    if(!player.actor)throw std::logic_error("retained monster target model is missing");
    const auto sphere=bounds_.Resolve(*player.actor);
    if(!sphere || !std::isfinite((*sphere)[3]) || (*sphere)[3]<0)
        throw std::logic_error("invalid retained monster target bounds");
    return 2.0*(*sphere)[3];
}
std::array<float,3> MonsterPlayerView::InteractionPosition(std::uint32_t token) const {
    const auto& player=players_.Slots()[PlayerIndex(token)];
    if(!player.actor)throw std::logic_error("retained monster target model is missing");
    for(float value:player.position)if(!std::isfinite(value))throw std::logic_error("invalid retained monster target position");
    return player.position;
}
std::array<float,3> MonsterPlayerView::InteractionForward(std::uint32_t token) const {
    const auto& player=players_.Slots()[PlayerIndex(token)];
    if(!player.actor)throw std::logic_error("retained monster target model is missing");
    for(float value:player.rotation)if(!std::isfinite(value))throw std::logic_error("invalid retained monster target rotation");
    const auto matrix=InstanceMatrix(player.position,player.rotation);
    return {matrix[8],matrix[9],matrix[10]};
}
std::array<float,3> MonsterPlayerView::TargetForward(std::uint32_t token) const {
    const auto index=PlayerIndex(token);
    const auto& player=players_.Slots()[index];
    if(!player.active || !player.actor)throw std::logic_error("monster target player is not active");
    const auto matrix=InstanceMatrix(player.position,player.rotation);
    return {matrix[8],matrix[9],matrix[10]};
}
}
