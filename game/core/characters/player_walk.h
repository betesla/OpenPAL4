#pragma once
#include "core/characters/player_action.h"
#include "core/scene/surface_motion.h"
namespace pal4::portable {
struct PlayerWalkCompletion {ScriptToken token;std::string error;};
using PlayerWalkMoved=std::function<void(std::uint32_t,Point3,Point3)>;
class PlayerWalks {
public:
    PlayerWalks(PlayerRoster& players,PlayerActions& actions,const CollisionMesh& collision,const Scene& world,PlayerWalkMoved moved);
    ~PlayerWalks();
    PlayerWalks(const PlayerWalks&)=delete;
    PlayerWalks& operator=(const PlayerWalks&)=delete;
    ScriptResponse Start(ScriptToken token,std::int32_t player,Point3 target,bool wait,bool backwards=false);
    ScriptResponse StartCurrent(ScriptToken token,Point3 target,bool wait);
    ScriptResponse End(ScriptToken token,std::int32_t player);
    // A script teleport supersedes this actor's walk, not a controller-only path.
    void CancelForPlacement(std::int32_t player);
    std::vector<PlayerWalkCompletion> Advance(float elapsed);
    bool Requested() const;
    bool Active() const;
    // Controller special motion borrows the same per-player CollisionActor
    // as script walks. Advance() remains the sole movement-frame consumer.
    std::uint32_t ControllerTargetFace(Point3 target);
    bool RequestControllerPath(std::uint32_t player,Point3 from,Point3 target,std::uint32_t face);
    void SetControllerPathSpeed(std::uint32_t player,float speed);
    void AddControllerPathVelocity(std::uint32_t player,Point3 value);
    bool ControllerPathActive(std::uint32_t player) const;
    std::size_t SceneFaceCount()const;
    void InitializeSceneProperties(std::uint32_t player);
    void ClearSceneProperties(std::uint32_t player);
    bool ScenePropertiesBound(std::uint32_t player)const;
    void WriteReport(std::ostream& output) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
