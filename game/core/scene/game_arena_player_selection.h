#pragma once
#include <cstdint>
#include <optional>
namespace pal4 {
class IGameArenaPlayerSelection {
public:
    virtual ~IGameArenaPlayerSelection()=default;
    virtual void SetControllerSceneMode(bool)=0;
    virtual bool PlayerZeroHasData()=0;
    virtual void ConvertLeaderZero()=0;
};
class GameArenaPlayerSelection final {
public:
    // Original5197CC..51981B inside519310. Absent scene record has no side
    // effects. Type2 never queries player membership or converts the leader.
    static void Apply(std::optional<std::uint32_t> actor_type,IGameArenaPlayerSelection&);
};
}
