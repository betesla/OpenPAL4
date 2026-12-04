#pragma once
#include "core/base/local_float_frame.h"

namespace pal4::portable {
class ActorController;
class PlayerRoster;
class IPlayerPlacementServices;

// Borrows the actual controlled player's resource and placement services.
// Returned endpoints borrow this object and cannot outlive it.
class LocalFloatPlayerCarrier final {
public:
    using RefreshFloor=std::function<std::uint32_t()>;
    LocalFloatPlayerCarrier(ActorController&,PlayerRoster&,IPlayerPlacementServices&,RefreshFloor);
    LocalFloatFrameServices Bind(std::function<void(float)> update_machine);
private:
    std::optional<std::uint32_t> ReadActorWord(std::uint32_t) const;
    LocalFloatActorBinding BindActor(std::uint32_t);
    std::uint32_t ActorIndex() const;
    ActorController& control_;
    PlayerRoster& players_;
    IPlayerPlacementServices& placement_;
    RefreshFloor refresh_floor_;
};
}
