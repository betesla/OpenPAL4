#pragma once
#include "core/scene/arena_skill_state.h"
#include "core/characters/monster_scene_runtime.h"

namespace pal4::portable {
// Both actual scene owners must outlive this service. No independent skill
// list is maintained: every visit reads the active ArenaSkillState records.
class MonsterSceneSkills final : private pal4::IMonsterDistanceTriggerRuntime {
public:
    MonsterSceneSkills(MonsterSceneRuntime&,ArenaSkillState&);
    void Visit(std::uint32_t manager);
private:
    double Distance(const std::array<float,3>&) override;
    void NotifyAt564(std::uint32_t) override;
    std::string AnimationName(std::uint32_t) override;
    bool NameEqualsIgnoreCase(std::string_view,std::string_view) override;
    bool SelectAnimation(std::uint32_t,std::string_view) override;
    MonsterSceneRuntime& scene_;
    ArenaSkillState& skills_;
    MonsterSceneActor* current_{};
};
}
