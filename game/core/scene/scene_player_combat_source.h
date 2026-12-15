#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pal4::portable {
struct PlayerProgress;
class RoleRecord;
[[nodiscard]] constexpr std::uint32_t ScenePlayerSkillToken(std::uint32_t actor_identity) noexcept {
    return actor_identity + 1620u;
}
struct PlayerSkillContext {
    std::int32_t skill_id{};
    std::uint64_t context{};
    std::uint32_t elapsed{};
    bool operator==(const PlayerSkillContext&) const = default;
};
struct PlayerActorState {
    // Original GameManagerProperty float group 5 (0x25c in the full image).
    static constexpr std::uint32_t race_attack_first_word = 0x25cu / 4u - 85u;
    static constexpr std::uint32_t race_attack_count = 7u;
    std::array<std::uint32_t,84> base{}, current{};
    std::vector<PlayerSkillContext> timed, permanent;
    // The native constructor leaves actor+708/+712 indeterminate. A value
    // appears here only after an actual source/Combat writer has set it.
    std::array<std::optional<std::uint32_t>,2> turn_values{};
};
struct PlayerRoleState {
    std::array<std::string,4> texts;
    std::array<std::uint32_t,8> words{};
    std::array<std::string,5> sounds;
    bool operator==(const PlayerRoleState&) const = default;
};
// HostServer property values retain their serialized key/value pair shape.
struct PlayerCollections {
    std::array<std::vector<std::uint32_t>,5> indexed;
    std::array<std::vector<std::array<std::uint32_t,2>>,5> properties;
    std::vector<std::uint32_t> learned;
    std::vector<std::int32_t> forbidden;
    bool operator==(const PlayerCollections&) const = default;
};
// Owns the Scene actor records and skill contexts used by Combat transfer.
class ScenePlayerCombatSource final {
public:
    void Initialize(const RoleRecord& role,const PlayerProgress& progress);
    void UpdateProgress(const PlayerProgress& progress);
    void SetPriority(std::uint32_t value);
    void SetModel(std::string model);
    void AdjustFavor(std::uint32_t role_index,std::int32_t delta);
    void RestoreVitalProperties(std::uint32_t health,std::uint32_t mana);
    [[nodiscard]] bool Ready() const noexcept { return ready_; }
    [[nodiscard]] const PlayerActorState& State() const;
    [[nodiscard]] const PlayerRoleState& Role() const;
    [[nodiscard]] const PlayerCollections& Collections() const;
    // Assigns the exact BASIC base record and Player current record after the
    // save adapter has validated them against the shared field schemas.
    void RestoreSavedRecords(const std::array<std::uint32_t,84>& base,
                            const std::array<std::uint32_t,84>& current);
    void SetTurnValue(std::uint32_t index,std::optional<std::uint32_t> value);
    void ApplyCombatState(PlayerActorState state,PlayerRoleState role,PlayerCollections collections);
    void RestoreSavedRoleAndCollections(const PlayerRoleState& role,
                                        const PlayerCollections& collections);
    // Caller has already applied the actual skill and retains its context.
    void AdoptTimed(PlayerSkillContext skill);
    void AdoptPermanent(PlayerSkillContext skill);
    void LearnStunt(std::uint32_t id);
    void SetSkillForbidden(std::int32_t id,bool forbidden);
private:
    friend class CombatPlayerWritebackStage;
    friend class ScenePlayerSkillPropertyHost;
    PlayerActorState state_;
    PlayerRoleState role_;
    PlayerCollections collections_;
    bool ready_{};
};
// Executes the actor-state subset of the original Player transfer with logical
// handles; the caller owns both source and returned contexts.
[[nodiscard]] PlayerActorState CopyPlayerActorState(const ScenePlayerCombatSource& source);
[[nodiscard]] PlayerRoleState CopyPlayerRoleData(const ScenePlayerCombatSource& source);
[[nodiscard]] PlayerCollections CopyPlayerCollections(const PlayerCollections& source);
[[nodiscard]] PlayerCollections CopyPlayerCollections(const ScenePlayerCombatSource& source);
}
