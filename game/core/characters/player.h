#pragma once
#include "core/characters/actor.h"
#include "core/combat/formation_rules.h"
#include "core/characters/role.h"
#include "core/scene/scene_player_combat_source.h"
#include "core/characters/actor_resource_storage.h"
#include "core/objects/base_object_lifecycle.h"
#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace pal4::portable {
// 均为数值；不包含原对象的虚表或32位地址。
struct PlayerStats {
    std::array<std::uint32_t,8> core{}; // 生命、怒气增量、真气、武、防、速、运、灵
    std::array<float,4> rates{}; // 四个浮点系数；字段顺序见实现。
    std::array<std::uint32_t,6> attack{};
    std::array<float,6> react{}, extract{};
    std::array<std::uint32_t,5> elements{}; // 水火雷风土
};
struct UpgradeRecord {
    std::uint32_t id{}, role_id{}, level{}, experience{};
    PlayerStats stats;
};
std::vector<UpgradeRecord> ReadUpgrades(std::istream& input);
struct PlayerProgress {
    PlayerStats base, effective;
    std::array<std::uint32_t,5> element_bonus{};
    std::int32_t level{}, experience{}, hp{}, mp{}, rage{};
    bool dead{};
};
struct PlayerSavedProgress {
    std::array<std::uint32_t,84> base_words{},current_words{};
    PlayerProgress progress;
};
struct PlayerSavedOwnerState {
    PlayerRoleState role;
    PlayerCollections collections;
    // Original PlayerManager slot tail DWORDs at schema offsets 2796..2820.
    std::array<std::optional<std::uint32_t>,7> mine_skill_words{};
    bool inventory_enabled{};
};
// 对应581690/57DB70：按原表顺序选择首条匹配，保留五灵基础值与加值。
PlayerProgress InitialPlayerProgress(const RoleRecord& role, std::span<const UpgradeRecord> upgrades);
struct PlayerSlot {
    std::string name;
    std::string world,scene,animation;
    RoleRecord role;
    std::unique_ptr<Actor> actor;
    PlayerProgress progress;
    ScenePlayerCombatSource combat_source;
    std::array<float,3> position{}, rotation{};
    std::array<std::uint32_t,6> equipment{};
    std::array<std::optional<std::uint64_t>,2> named_weapon_effects{};
    // Owns the script-attached ordinary weapon fields, not the resource prefix.
    pal4::BaseObjectState script_hand_state{};
    // Authoritative typed owner for the seven original slot-tail EMS fields.
    std::array<std::optional<std::uint32_t>,7> mine_skill_words{};
    std::uint32_t script_index{}; // 原脚本组件的排序字段；换队长时交换。
    bool auto_seek{true};
    bool active{}, inventory_enabled{};
    // Original +B10; only the real attachment/removal owner may change it.
    bool script_collision_attached{};
};
struct PlayerLeaderSceneCallbacks {
    std::function<void(std::uint32_t)> leave,enter;
};
class PlayerRoster {
public:
    void SetCombatFormation(CombatFormationRules rules) {
        rules.Validate();
        SetCombatLineup({std::move(rules),{}});
    }
    const CombatLineup& BattleLineup() const {
        static const CombatLineup normal{};
        const auto& selected=formation_detail::selection;
        return selected.owner==this?selected.rules:normal;
    }
    void SetCombatLineup(CombatLineup rules) {
        rules.Validate();
        auto& selected=formation_detail::selection;
        if(!rules.Temporary() && rules.guests.empty() && rules.limit==3 && !rules.enemy_hud) {
            if(selected.owner==this)selected={};
            return;
        }
        if(selected.owner && selected.owner!=this)
            throw std::logic_error("another chapter owns the combat formation override");
        selected={this,std::move(rules)};
    }
    const CombatFormationRules& CombatFormation() const {
        return BattleLineup();
    }
    using ActorLoader=std::function<Actor(std::string_view)>;
    void Clear() noexcept;
    void Prepare(const RoleCatalog& roles, std::span<const UpgradeRecord> upgrades, const ActorLoader& load);
    // Final519960 flag/action preparation only; camera retirement belongs to
    // scene release, not ResetData. Call with the current leader after selection.
    void EnterScene(std::string_view world,std::string_view scene);
    void EnterScene(std::string_view world,std::string_view scene,std::uint32_t index);
    // Original519310 player-selection phase, before519960 activation. Caller
    // has retired prior cameras and rebound actual resources to the destination.
    void PrepareSceneTransition(std::string_view world,std::string_view scene,std::uint32_t scene_type,
        const std::function<void(bool)>& set_controller_mode,
        const std::function<void(std::uint32_t)>& bind_actor,
        const std::function<void(std::uint32_t,std::string_view)>& select_action);
    // IDA 441730: same index returns before any scene work. The callback
    // binds controller/GPU resources after arena membership has transferred.
    void SetLeader(std::int32_t index,const std::function<void(std::uint32_t)>& bind_actor,
                   const std::function<void(std::uint32_t,std::string_view)>& select_action={},
                   const PlayerLeaderSceneCallbacks& scene={});
    void SetAutoSeek(bool enabled);
    // Uses the original Player schema slot offsets (2796..2820), so generic
    // integer property adapters can route to this same owner.
    std::uint32_t MineSkillProperty(std::uint32_t player,std::uint32_t slot_offset)const;
    void SetMineSkillProperty(std::uint32_t player,std::uint32_t slot_offset,
                              std::uint32_t value);
    void SelectAction(std::uint32_t index,std::string_view action);
    void SetPosition(std::uint32_t index,std::array<float,3> position);
    void SetRotation(std::uint32_t index,std::array<float,3> rotation);
    void BindResource(std::uint32_t,PlayerResourceBinding);
    void ReplaceDetachedModel(std::uint32_t,std::string,std::unique_ptr<Actor>);
    std::shared_ptr<SceneObjectResource> Resource(std::uint32_t)const;
    std::span<const std::uint32_t> ResourceWords(std::uint32_t)const;
    pal4::BaseObjectState& ScriptHandState(std::uint32_t index);
    std::size_t ResourceCount()const noexcept;
    void EnterResource(std::uint32_t);
    void LeaveResource(std::uint32_t);
    void LeaveResourceScene();
    void UpdateResource(std::uint32_t,float);
    void VisitActive(const std::function<void(std::uint32_t)>&)const;
    // Original property slot 0x54, index 7; updates the scene and Combat source.
    std::int32_t AdjustHealth(std::uint32_t index,std::int32_t delta);
    std::int32_t AdjustRage(std::uint32_t index,std::int32_t delta);
    std::int32_t AdjustMana(std::uint32_t index,std::int32_t delta);
    void AdjustFavor(std::int32_t first,std::int32_t second,std::int32_t delta);
    void LearnStunt(std::uint32_t player,std::uint32_t id);
    void SetSkillForbidden(std::int32_t player,std::int32_t id,bool forbidden);
    void RefillSavePointVitals();
    // Applies all four staged BASIC/Player combat records without recomputing
    // saved status words or discarding opaque words.
    void RestoreSavedProgress(const std::array<PlayerSavedProgress,4>& progress);
    void RestoreSavedOwnerState(
        const std::array<PlayerSavedOwnerState,4>& state);
    void ApplyCombatResult(std::uint32_t index,ScenePlayerCombatSource source,
                           const std::array<std::uint32_t,6>& equipment,PlayerProgress progress);
    std::uint32_t Leader() const noexcept { return leader_; }
    [[nodiscard]] std::uint32_t SceneHudLeader() const;
    const std::array<PlayerSlot,4>& Slots() const noexcept { return slots_; }
    bool Prepared() const noexcept { return prepared_; }
    bool GraphicsSuspended()const noexcept{return graphics_suspended_;}
    // Scene-wide logical identity, not a native actor pointer or ObjectMemory image.
    static std::uint32_t ActorIdentityValue(std::uint32_t index);
    std::uint32_t ActorIdentity(std::uint32_t index) const;
    std::optional<std::uint32_t> FindActorIdentity(std::uint32_t identity) const noexcept;
    // Original4404D0 mirrors the party priority in two x86 fields. Portable
    // consumers share script_index as their single canonical representation.
    void SetPartyOrder(std::uint32_t player,std::uint32_t order);
    void SetScriptPriority(std::uint32_t player,std::int32_t priority);
private:
    friend class CombatPlayerWritebackStage;
    friend class ScenePlayerSkillPropertyHost;
    friend class PlayerMagicLearning;
    friend class PlayerEquipment;
    friend class PlayerActions;
    friend class PlayerGraphicsResume;
    friend class PlayerSceneScripts;
    void RequireGraphicsRunning()const;
    struct LeaderRuntime;
    std::array<PlayerSlot,4> slots_;
    std::array<PlayerResourceBinding,4> resources_;
    std::array<bool,4> resource_entered_{};
    std::string world_,scene_;
    std::uint32_t leader_{};
    bool prepared_{};
    bool graphics_suspended_{};
};
void WritePlayerReport(std::ostream& output, const PlayerRoster& roster);
// Bounded navigation snapshot for remote input driving. Includes exact float
// bits without serializing actor resources, equipment or role databases.
void WritePlayerNavigationReport(std::ostream& output,const PlayerRoster& roster);
} // namespace pal4::portable
