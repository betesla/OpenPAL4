#pragma once
#include "core/combat/request_config.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_actor_registry.h"
#include <array>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace pal4::portable {
class ICombatPlayerStatBinding;
class CombatStageEntry;
class CombatActorStart;
// Start-facing model owner. This does not register actors in the Combat event
// router or stage and cannot commit Combat ready by itself.
class CombatRoster final {
public:
    struct PlayerBinding {
        std::string requested_model;
        ICombatLiveStatEvents* events{};
        IPlayerCacheActivation* activation{};
        std::array<ICombatLiveStatEvents*,5> extensions{};
    };
    struct PlayerEntry {
        std::uint32_t source_index{},position{},actor{};
        std::unique_ptr<CombatPlayerModel> model;
        ICombatPlayerStatBinding* stat_binding{};
    };
    CombatRoster(const OriginalCombatData&,CombatActorRegistry&,CombatModelPool&);
    // Original quick mode registers combat actors without model children.
    CombatRoster(const OriginalCombatData&,CombatActorRegistry&);
    ~CombatRoster();
    CombatRoster(const CombatRoster&)=delete;
    CombatRoster& operator=(const CombatRoster&)=delete;
    // Entries created before a failure remain owned, matching Start's partial
    // progress. Abnormal state 1 requires the unbound original skill17020.
    void CreateMonsters(const ChapterCombatRequestConfig&,std::uint32_t config,std::int32_t count);
    void CreatePlayers(const PlayerRoster&,std::span<const EquipmentInstance>,
                       const std::array<PlayerBinding,4>&);
    [[nodiscard]] bool HasPlayers() const noexcept;
    [[nodiscard]] std::uint32_t FormationLimit() const noexcept {return limit_;}
    [[nodiscard]] bool TemporaryParty() const noexcept {return temporary_;}
    // All persistent entries precede guest instances. Legacy report and
    // writeback iterators must not traverse the guest suffix.
    [[nodiscard]] std::size_t BaseCount() const noexcept {
        std::size_t count=0;
        for(const auto& p:players_)if(p.source_index<4)++count;
        return count;
    }
    void MarkManagedGuests() noexcept {managed_=true;}
    [[nodiscard]] bool ManagedGuests() const noexcept {return managed_;}
    [[nodiscard]] bool EnemyHud() const noexcept {return enemy_hud_;}
    [[nodiscard]] bool HasModelPool() const noexcept {return model_pool_!=nullptr;}
    [[nodiscard]] const std::vector<std::unique_ptr<CombatMonsterModel>>& Monsters() const noexcept;
    [[nodiscard]] const std::vector<PlayerEntry>& Players() const noexcept;
    // A temporarily substituted player remains in the first roster and may
    // be staged again later in this same battle.
    void MarkPlayerReserve(std::uint32_t actor);
    [[nodiscard]] std::uint32_t MonsterActor(std::size_t index) const;
    // Skill collections must be cleaned by the real skill owner first.
    void Clear();
private:
    friend class CombatStageEntry;
    friend class CombatActorStart;
    void CreateSummonedMonster(std::int32_t id, const std::function<void(std::uint32_t)>& on_created);
    void AppendMonster(std::int32_t id, std::uint32_t slot, std::int32_t state,
                       const std::function<void(std::uint32_t)>& on_created);
    friend class CombatSystemManagerEvents;
    void CreateMonsters(const ChapterCombatRequestConfig&,std::uint32_t config,std::int32_t count,
                        const std::function<void(std::uint32_t)>& on_created);
    void CreatePlayers(const PlayerRoster&,std::span<const EquipmentInstance>,
                       const std::array<PlayerBinding,4>&,
                       const std::function<void(std::uint32_t)>& prepare_source,
                       const std::function<void(std::uint32_t)>& on_created);
    void SetPlayerPosition(std::uint32_t actor,std::uint32_t position);
    const OriginalCombatData& data_;
    CombatActorRegistry& registry_;
    CombatModelPool* model_pool_{};
    std::vector<std::unique_ptr<CombatMonsterModel>> monsters_;
    std::vector<std::uint32_t> monster_tokens_;
    std::vector<PlayerEntry> players_;
    bool busy_{};
    bool stage_bound_{};
    std::uint8_t limit_{3};
    bool temporary_{},enemy_hud_{},managed_{};
};
}
