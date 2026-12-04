#pragma once
#include "core/characters/player_action.h"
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
    void BindNpcs(INpcPlacement* npcs);
    ScriptResponse StartNpc(ScriptToken token,std::string_view name,float angle,bool wait);
    ScriptResponse FaceNpcToNpc(ScriptToken token,std::string_view source,std::string_view target,bool wait);
    ScriptResponse FaceNpcToCurrent(ScriptToken token,std::string_view source,bool wait);
    ScriptResponse FaceCurrentToNpc(ScriptToken token,std::string_view target,bool wait);
    ScriptResponse ResetNpcDirection(ScriptToken token,std::string_view name);
    std::vector<PlayerTurnCompletion> Advance(float elapsed);
    void WriteReport(std::ostream& output) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
