#pragma once
#include "core/characters/player.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pal4::portable {
struct EquipmentCatalog;
struct EquipmentInstance;
struct EquipmentEnchantment {
    std::uint32_t skill{};
    std::string info,name;
    // Only weapon categories 0..2 replace the effect; others retain it.
    std::optional<std::string> effect;
};
struct EquipmentInventorySaveEntry {
    std::uint32_t sequence{},definition{},type{},skill{};
    PlayerStats stats;
    std::vector<RoleField> fields;
    std::array<std::string,13> archive_texts;
    std::array<std::uint32_t,2> archive_reserved_words{};
};
struct EquipmentInventorySaveState {
    std::uint32_t next_sequence{1};
    std::vector<EquipmentInventorySaveEntry> instances;
    std::vector<std::uint32_t> recent;
    std::vector<std::uint32_t> seen;
};
// Owns the equipment collection, independently of character equipment slots.
// Both rewards and ScriptPlayerEquipment use the original CollectionSlotGroup
// acquisition kernel. Logical tokens never contain host pointers.
class EquipmentInventory {
public:
    explicit EquipmentInventory(const EquipmentCatalog&);
    ~EquipmentInventory();
    EquipmentInventory(const EquipmentInventory&)=delete;
    EquipmentInventory& operator=(const EquipmentInventory&)=delete;
    std::uint32_t Acquire(std::uint32_t definition);
    bool Remove(std::uint32_t sequence);
    // The observer borrows its target and must be cleared before it retires.
    void BindDiscoveryObserver(std::function<void(std::uint32_t)> observer);
    const std::vector<EquipmentInstance>& Instances()const;
    std::span<const std::uint32_t> Recent()const;
    bool Seen(std::uint32_t definition)const;
    const EquipmentCatalog& Catalog()const noexcept;
    const EquipmentInstance& Instance(std::uint32_t token)const;
    // Callers must reject worn instances unless they also refresh their owner.
    bool SetStrengthenedStats(std::uint32_t sequence,const PlayerStats&,std::uint32_t potential);
    bool SetEnchantment(std::uint32_t sequence,const EquipmentEnchantment&);
    EquipmentInventorySaveState CaptureSaveState()const;
    void RestoreSaveState(const EquipmentInventorySaveState&);
    EquipmentInventorySaveEntry SaveDefinition(std::uint32_t definition)const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
