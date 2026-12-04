#pragma once
#include <cstdint>
#include <functional>
#include <memory>

namespace pal4::portable {
class CombatActorRegistry;
// Visitors must traverse actual stage rosters under their mutation guards.
class ICombatActorFrameStage {
public:
    virtual ~ICombatActorFrameStage()=default;
    virtual void VisitPlayers(const std::function<void(std::uint32_t)>&)=0;
    virtual void VisitMonsters(const std::function<void(std::uint32_t)>&)=0;
};
class ICombatActorFrameServices {
public:
    virtual ~ICombatActorFrameServices()=default;
    virtual bool HasModel(std::uint32_t actor)=0;
    virtual void UpdateResource(std::uint32_t actor,float elapsed)=0;
    virtual void UpdateBounds(std::uint32_t actor)=0;
    virtual void UpdatePlayerActivities(float elapsed)=0;
    virtual void UpdateMonsterActivities(float elapsed)=0;
    virtual void UpdateTasks(float elapsed)=0;
};
// ActorManager 529A90 / stage 53B3E0 composition; all services are live owners.
class CombatActorFrameUpdate final {
public:
    CombatActorFrameUpdate(CombatActorRegistry&,ICombatActorFrameStage&,ICombatActorFrameServices&);
    ~CombatActorFrameUpdate();
    CombatActorFrameUpdate(const CombatActorFrameUpdate&)=delete;
    CombatActorFrameUpdate& operator=(const CombatActorFrameUpdate&)=delete;
    void Update(float elapsed);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
