#pragma once
#include "core/scene/gob_machine_inventory.h"
#include "core/scene/scene_objects.h"
#include "core/inventory/inventory.h"
#include "core/characters/player_equipment.h"
#include "core/resources/text_catalog.h"

namespace pal4::portable {
class InteractionHints;
class SoundServices;
// Borrows the real chapter owners. Retire SceneObjects before this adapter,
// and this adapter before inventories, catalogs, hints and sound services.
class MachineServices final : public pal4::IGobMachineInventoryRuntime {
public:
    MachineServices(Inventory&, PlayerEquipment&, const PropertyCatalog&,
        const EquipmentCatalog&, const TextCatalog&, InteractionHints&, SoundServices&,
        std::function<void(std::uint32_t)> record_event);
    MachineServices(const MachineServices&)=delete;
    MachineServices& operator=(const MachineServices&)=delete;
    SceneMachineBindings Bindings();
    std::uint32_t MachineConfigNode(std::uint32_t) override;
    std::uint32_t FindCondition(std::uint32_t,std::uint32_t) override;
    std::int32_t ReadConditionInt(std::uint32_t,std::string_view,std::int32_t) override;
    std::uint32_t FindInventoryItem(std::int32_t,std::uint32_t) override;
    std::int32_t ItemCount(std::uint32_t) override;
    bool CreateHintWindow() override;
    std::string PropertyName(std::int32_t) override;
    std::string InventoryItemName(std::uint32_t) override;
    std::string FormatGameHint(std::uint32_t,std::string_view,std::int32_t) override;
    void RemoveInventoryItem(std::int32_t,std::int32_t) override;
    void ShowHint(std::string_view,float,float,float,std::uint32_t,std::uint32_t) override;
private:
    InventoryRecord Record(std::uint32_t) const;
    Inventory& inventory_;
    PlayerEquipment& equipment_;
    const PropertyCatalog& properties_;
    const EquipmentCatalog& equipment_catalog_;
    const TextCatalog& text_;
    InteractionHints& hints_;
    SoundServices& sounds_;
    std::function<void(std::uint32_t)> record_event_;
    std::uint32_t condition_window_{};
};
} // namespace pal4::portable
