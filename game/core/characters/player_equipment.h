#pragma once
#include "core/characters/player.h"
#include <unordered_map>
#include <vector>
#include <span>

namespace pal4::portable {
class EquipmentInventory;
struct OriginalTable;
struct EquipmentDefinition {
    std::uint32_t id{}, type{}, skill{};
    PlayerStats stats;
    std::vector<RoleField> fields; // 保留完整原表字段；文本已转UTF-8。
};
struct EquipmentCatalog {
    std::array<std::uint32_t,7> classes{};
    std::unordered_map<std::uint32_t,EquipmentDefinition> definitions;
};
// Legacy P4EQ reader retained for diagnostics/tests. Production catalogs come
// from ReadOriginalPlayerData and the user's original database.cpk in C++.
EquipmentCatalog ReadEquipment(std::istream& input);
struct EquipmentInstance {
    std::uint32_t sequence{},definition{};
    EquipmentDefinition snapshot; // 原4C44A0复制定义；每个实例拥有独立字段和属性。
};
// Applies the six actual equipped records to a current Player property image.
// Skill effects are processed separately by the live skill owner.
void ApplyPlayerEquipmentStats(std::array<std::uint32_t,84>& current,
    const std::array<std::uint32_t,6>& equipment,std::span<const EquipmentInstance> instances);
class PlayerEquipment {
public:
    PlayerEquipment(PlayerRoster& players,const EquipmentCatalog& catalog);
    ~PlayerEquipment();
    PlayerEquipment(const PlayerEquipment&)=delete;
    PlayerEquipment& operator=(const PlayerEquipment&)=delete;
    void Add(std::int32_t player,std::uint32_t equipment);
    void SetPlayerLevel(std::int32_t player,std::int32_t level,
        std::span<const UpgradeRecord> upgrades,const OriginalTable& stunts);
    void RestorePartyVital(bool health);
    // Original giPlayerInTeam/giPlayerOutTeam. Returns true for a change.
    bool ChangePartyMembership(std::int32_t player,bool adding);
    [[nodiscard]] bool OwnsRoster(const PlayerRoster&) const noexcept;
    [[nodiscard]] std::array<std::array<std::uint32_t,6>,4>
        ParseSavedSlotTexts(
            const std::array<std::array<std::string,6>,4>& text) const;
    // Follows NativePlayerLoadFields: parse ERES with ScriptInventoryText and
    // write each bounded slot through InventoryItemSlots::SetIndexed.
    void RestoreSavedSlotTexts(
        const std::array<std::array<std::string,6>,4>& text);
    // Follows GameConfigLoader's final CA_HP then CA_MP setter sequence.
    void ReapplySavedVitals(
        const std::array<std::array<std::int32_t,2>,4>& hp_mp);
    // Original 4C44A0 acquisition, without equipping or refreshing a player.
    // Returns the new instance sequence, or zero for a missing definition/type.
    std::uint32_t Acquire(std::uint32_t equipment);
    [[nodiscard]] bool IsEquipped(std::uint32_t sequence) const;
    bool RemoveUnequipped(std::uint32_t sequence);
    bool Seen(std::uint32_t equipment)const;
    std::span<const std::uint32_t> Recent()const;
    void WriteReport(std::ostream& output) const;
    const std::vector<EquipmentInstance>& Instances() const;
    // Machine rewards and player equipment share this actual stock owner.
    EquipmentInventory& Stock();
    const EquipmentInventory& Stock() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
