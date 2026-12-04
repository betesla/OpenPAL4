#pragma once

#include "core/characters/monster_interaction_processor.h"
#include "core/characters/monster_combat_handoff.h"
#include "core/characters/monster_player_view.h"
#include "core/characters/monster_scene_runtime.h"
#include <functional>

namespace pal4::portable {

// All services and scene objects are borrowed and must outlive this dispatcher.
// Collision registration must use the same manager tokens as the scene actors.
struct MonsterCollisionServices {
    MonsterSceneRuntime& scene;
    MonsterPlayerView& players;
    const ActorController& controller;
    IMonsterInteractionRuntime& scripts;
    IMonsterCombatHandoffServices& scratch_document;
    std::function<bool(std::uint32_t)> registered;
    std::function<void()> prepare;
    std::function<void()> stop_movement;
    std::function<void()> clear_game_state;
    std::function<std::string()> arena_name;
    std::function<void(std::uint32_t,float)> collect;
    std::function<void(std::uint32_t,std::int32_t)> enter_combat;
    std::function<void(std::uint32_t,bool,std::uint32_t)> fallback;
    // Actual source format, independent of the ScriptStack module/cache name.
    std::function<bool()> csb_mode;
};

class MonsterCollisionCallbacks final {
public:
    explicit MonsterCollisionCallbacks(MonsterCollisionServices);
    ~MonsterCollisionCallbacks();
    MonsterCollisionCallbacks(const MonsterCollisionCallbacks&)=delete;
    MonsterCollisionCallbacks& operator=(const MonsterCollisionCallbacks&)=delete;
    void Event(std::uint32_t callback,bool entering,std::uint32_t previous);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
