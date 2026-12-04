#include "core/base/local_float_player_carrier.h"
#include "core/characters/controller.h"
#include "core/characters/pal_actor_control.h"
#include "core/characters/player.h"
#include "core/characters/player_placement.h"
#include "core/scene/scene_object_resource.h"
#include <bit>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::uint32_t control_handle=0x1000,actor_handle=0x2000,clump_handle=0x3000,frame_handle=0x4000;
void Check(bool valid,const char* message){if(!valid)throw std::logic_error(message);}
}
LocalFloatPlayerCarrier::LocalFloatPlayerCarrier(ActorController& control,PlayerRoster& players,
    IPlayerPlacementServices& placement,RefreshFloor refresh_floor)
    :control_(control),players_(players),placement_(placement),refresh_floor_(std::move(refresh_floor)){
    if(!refresh_floor_)throw std::invalid_argument("LocalFloat requires the current floor attribute owner");
}
std::uint32_t LocalFloatPlayerCarrier::ActorIndex() const {
    const auto index=control_.State().actor;
    Check(players_.Prepared() && index && *index<players_.Slots().size() &&
        control_.OriginalState().words[1]==*index+1,"LocalFloat player is not controlled by the live actor");
    return *index;
}
std::optional<std::uint32_t> LocalFloatPlayerCarrier::ReadActorWord(std::uint32_t address) const {
    if(address==control_handle+4u)return control_.State().actor?actor_handle:0u;
    if(address==actor_handle+0x14u)return clump_handle;
    if(address==clump_handle+4u)return frame_handle;
    if(address>=actor_handle+0xa0u && address<=actor_handle+0xa8u && address%4==0)
        return std::bit_cast<std::uint32_t>(players_.Slots()[ActorIndex()].rotation[(address-actor_handle-0xa0u)/4]);
    return {};
}
LocalFloatActorBinding LocalFloatPlayerCarrier::BindActor(std::uint32_t handle) {
    Check(handle==actor_handle,"unknown LocalFloat player handle");
    const auto index=ActorIndex();
    auto resource=players_.Resource(index);
    Check(bool(resource),"LocalFloat carrying requires the player's actual canonical resource");
    return {actor_handle,clump_handle,frame_handle,
        [resource](const ActorRootEvent& event){return resource->ApplyCarriedRootEvent(event);},
        [resource]{return resource->QueryRootRotation();},
        [this,index](auto delta){
            auto position=players_.Slots()[index].position;
            for(std::size_t axis=0;axis<3;++axis)position[axis]+=delta[axis];
            players_.SetPosition(index,position);
        },
        [this,index](auto position){players_.SetPosition(index,position);},
        [this,index](auto delta){
            auto rotation=players_.Slots()[index].rotation;
            for(std::size_t axis=0;axis<3;++axis)rotation[axis]+=delta[axis];
            players_.SetRotation(index,rotation);
        }};
}
LocalFloatFrameServices LocalFloatPlayerCarrier::Bind(std::function<void(float)> update_machine) {
    if(!update_machine)throw std::invalid_argument("LocalFloat requires its canonical Machine updater");
    return {std::move(update_machine),[]{return control_handle;},
        [this](std::uint32_t actor){return BindActor(actor);},
        [this](std::uint32_t position,std::uint32_t rotation){
            Check(position==actor_handle+0xacu && rotation==actor_handle+0xa0u,"foreign LocalFloat minimap actor");
            const auto index=ActorIndex();
            const auto& player=players_.Slots()[index];
            placement_.UpdateGrid(player.position,player.rotation);
        },[this]{return refresh_floor_();},
        [this](std::uint32_t address){return ReadActorWord(address);}};
}
}
