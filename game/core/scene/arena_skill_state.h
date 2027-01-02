#pragma once
#include <cstdint>
#include <memory>
#include <array>
#include <optional>
#include <string_view>
#include <functional>
#include "core/characters/monster_distance_trigger.h"

namespace pal4::portable {

struct ArenaSignpostPlayer {std::array<float,3> position{};float yaw{};};
struct ArenaSignpostEffect {std::uint32_t id{0xffffffffu},owner{};};
// The backend and its effect/scene owners outlive ArenaSkillState::Close().
class ArenaSignpostBackend {
public:
    virtual ~ArenaSignpostBackend()=default;
    virtual std::optional<ArenaSignpostPlayer> Player(unsigned index)=0;
    virtual std::uint32_t CreateActor()=0;
    virtual void LoadActor(std::uint32_t actor,unsigned index)=0;
    virtual void LoadSnare(std::uint32_t actor,std::uint32_t serial)=0;
    virtual void SetAnimationRestart(std::uint32_t actor,std::uint32_t flag)=0;
    virtual void AdvanceActor(std::uint32_t actor,float elapsed)=0;
    virtual void PlaySkillSound(std::string_view name)=0;
    // Apply the corresponding original minimap callback to live scene objects.
    virtual void UpdateTreasureDiscovery(bool enabled)=0;
    virtual void UpdateOreDiscovery(bool enabled)=0;
    virtual void SetPosition(std::uint32_t actor,const std::array<float,3>&)=0;
    virtual void SetRotation(std::uint32_t actor,float yaw)=0;
    virtual void Attach(std::uint32_t actor)=0;
    virtual void Detach(std::uint32_t actor)=0;
    virtual void SetColor(std::uint32_t actor,std::uint32_t color)=0;
    virtual void DestroyActor(std::uint32_t actor)=0;
    virtual ArenaSignpostEffect CreateEffect(std::string_view name,const std::array<float,3>&)=0;
    virtual bool EffectActive(ArenaSignpostEffect)=0;
    virtual void StopEffect(ArenaSignpostEffect)=0;
};

class ArenaSkillState {
public:
    ArenaSkillState();
    ~ArenaSkillState();
    ArenaSkillState(const ArenaSkillState&)=delete;
    ArenaSkillState& operator=(const ArenaSkillState&)=delete;

    void BindSignpostBackend(ArenaSignpostBackend&);
    std::uint32_t PlaceSignpost(unsigned player_index);
    // Original trap (0), treasure (1), Enthrall (2) and ore discovery (3).
    std::uint32_t UsePlayerSkill(unsigned player_index);
    // Includes the marker fade update; do not also call UpdateSignpostFade.
    void UpdateSceneSkills(float elapsed);
    void UpdateSignpostFade(float elapsed);
    void ResetForScene();
    std::uint32_t HideSkillObject();
    // Restore existing second-array markers through shared 522190; does not
    // create markers or substitute an empty array for populated scene state.
    std::uint32_t ShowSignpost();
    // Visits this owner's real first-array records through shared 521510.
    // The callback may consume active, as 435150 does, but cannot invent or
    // replace skill records. No other owner operation is allowed in a visit.
    using Visitor=std::function<std::uint32_t(pal4::MonsterDistanceTriggerState&,std::uint32_t)>;
    std::uint32_t VisitObjects(const Visitor&);
    // Only valid during VisitObjects; returns the live backend actor identity.
    std::optional<std::uint32_t> ActorForRecord(std::uint32_t record) const;
    void Close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
