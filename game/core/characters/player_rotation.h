#pragma once
#include "core/characters/player.h"
#include "core/characters/player_notifications.h"
namespace pal4::portable {
class INpcPlacement;
class PlayerRotation {
public:
    PlayerRotation(PlayerRoster& players,PlayerNotifications& notifications);
    ~PlayerRotation();
    PlayerRotation(const PlayerRotation&)=delete;
    PlayerRotation& operator=(const PlayerRotation&)=delete;
    void SetCurrentAngle(float angle);
    void SetAngle(std::int32_t player,float angle);
    void SetNpcAngle(INpcPlacement&,std::string_view name,float angle);
    void WriteReport(std::ostream& output) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
