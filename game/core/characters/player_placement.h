#pragma once
#include "core/characters/player.h"
#include "core/scene/scene_movement.h"
#include "core/characters/player_notifications.h"
#include "core/scripting/script_stack.h"
#include <stdexcept>
namespace pal4::portable {
class INpcPlacement {
public:
    virtual ~INpcPlacement()=default;
    virtual std::uint32_t FindPlacementNpc(std::string_view name) const=0;
    virtual void SetPlacementNpcPosition(std::uint32_t npc,Point3 position)=0;
    virtual Point3 PlacementNpcPosition(std::uint32_t npc) const=0;
    virtual bool SetPlacementNpcAction(std::uint32_t npc,std::string_view action)=0;
    virtual Point3 PlacementNpcRotation(std::uint32_t npc) const=0;
    virtual float PlacementNpcBaselineYaw(std::uint32_t npc) const=0;
    virtual void SetPlacementNpcRotation(std::uint32_t npc,Point3 rotation)=0;
    virtual bool SetPlacementNpcTimedAction(std::uint32_t npc,std::string_view action,float blend)=0;
    virtual void CleanupPlacementNpcWeaponEffects(std::uint32_t npc)=0;
};
class IPlayerPlacementServices {
public:
    virtual ~IPlayerPlacementServices()=default;
    virtual void FollowPlayer(std::uint32_t player)=0;
    virtual void UpdateFloorAttributes(unsigned child,const FloorHit& hit)=0;
    virtual void UpdateGrid(Point3 position,Point3 rotation)=0;
    virtual void SelectAnimation(std::uint32_t player,std::string_view action)=0;
    virtual bool HasMovementComponent(std::uint32_t)const{throw std::logic_error("placement movement component is unavailable");}
    virtual void SetAnimationRestart(std::uint32_t,bool){throw std::logic_error("placement animation restart is unavailable");}
};
class PlayerPlacement {
public:
    PlayerPlacement(PlayerRoster& players,SceneMovement& movement,IPlayerPlacementServices& services,PlayerNotifications& notifications);
    ~PlayerPlacement();
    PlayerPlacement(const PlayerPlacement&)=delete;
    PlayerPlacement& operator=(const PlayerPlacement&)=delete;
    void SetCurrent(Point3 position);
    void Set(std::int32_t index,Point3 position);
    void SetImmediateTransform(std::int32_t index,Point3 position,float yaw);
    void SetNpc(INpcPlacement& npcs,std::string_view name,Point3 position);
    bool StartTimedMove(ScriptToken,float duration,Point3 target,bool wait);
    void AdvanceTimedMoves(float,ScriptStack&);
    bool CancelTimedMove(ScriptToken);
    void ProcessWaitHandlers();
    void WriteReport(std::ostream& output) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
