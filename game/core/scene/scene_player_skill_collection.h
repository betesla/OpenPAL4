#pragma once
#include "core/scene/scene_player_combat_source.h"
#include <functional>
#include <memory>
#include <vector>

namespace pal4::portable {
class CombatSkillSystemOwner;
class ScenePlayerSkillExecution;
class ScenePlayerSkillPropertyHost;
// Borrows the actual Scene lists and callbacks for its entire lifetime.
class ScenePlayerSkillCollection final {
public:
    ScenePlayerSkillCollection(CombatSkillSystemOwner&,ScenePlayerSkillExecution&,
        std::vector<PlayerSkillContext>& timed,std::vector<PlayerSkillContext>& permanent,
        std::function<void()> refresh,std::function<void()> health);
    ScenePlayerSkillCollection(CombatSkillSystemOwner&,ScenePlayerSkillExecution&,
        ScenePlayerSkillPropertyHost&,std::function<void()> refresh,std::function<void()> health);
    ~ScenePlayerSkillCollection();
    ScenePlayerSkillCollection(const ScenePlayerSkillCollection&)=delete;
    ScenePlayerSkillCollection& operator=(const ScenePlayerSkillCollection&)=delete;
    bool Apply(std::int32_t skill_id);
    // Immediate original trigger with the Scene Player as source and target.
    bool Trigger(std::int32_t skill_id);
    // Original mode 0: mark matching timed entries only; the shared routine
    // invokes refresh when a removed record has trigger 1.
    std::uint8_t CleanupTimedGroup(std::uint32_t group);
    void Refresh();
    void Process(std::uint32_t trigger);
    void Cleanup();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
