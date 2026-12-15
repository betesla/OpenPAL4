#pragma once
#include "core/characters/player_action.h"
#include <optional>
namespace pal4::portable {
class INpcPlacement;
struct PlayerTurnCompletion {ScriptToken token;std::string error;};
class PlayerTurns {
public:
    PlayerTurns(PlayerRoster& players,PlayerActions& actions);
    ~PlayerTurns();
    PlayerTurns(const PlayerTurns&)=delete;
    PlayerTurns& operator=(const PlayerTurns&)=delete;
    ScriptResponse Start(ScriptToken token,std::int32_t index,float angle,bool wait);
    ScriptResponse FacePlayer(ScriptToken token,std::int32_t source,std::int32_t target,bool wait);
    ScriptResponse FacePlayerToNpc(ScriptToken token,std::int32_t source,std::string_view target,bool wait);
    void BindNpcs(INpcPlacement* npcs);
    ScriptResponse StartNpc(ScriptToken token,std::string_view name,float angle,bool wait);
    ScriptResponse FaceNpcToNpc(ScriptToken token,std::string_view source,std::string_view target,bool wait);
    ScriptResponse FaceNpcToCurrent(ScriptToken token,std::string_view source,bool wait);
    ScriptResponse FaceNpcToPlayer(ScriptToken token,std::string_view source,std::int32_t target,bool wait);
    ScriptResponse FaceCurrentToNpc(ScriptToken token,std::string_view target,bool wait);
    ScriptResponse FaceCurrentToObject(ScriptToken,std::string_view target,
                                      std::optional<std::array<float,3>> position,bool wait);
    bool Cancel(ScriptToken);
    ScriptResponse ResetNpcDirection(ScriptToken token,std::string_view name);
    std::vector<PlayerTurnCompletion> Advance(float elapsed);
    void WriteReport(std::ostream& output) const;
    void RetireNpc(std::uint32_t handle);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
