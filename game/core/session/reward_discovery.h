#pragma once
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/inventory/equipment_inventory.h"
#include "core/inventory/inventory.h"
#include <stdexcept>

namespace pal4::portable {
// All four borrowed owners must outlive this binding. The snapshot must be the
// same source and sink used by the application's settings file reader/writer.
class ChapterRewardDiscovery final {
public:
    ChapterRewardDiscovery(Inventory& items, EquipmentInventory& equipment,
                           DialogManagerState& settings, NativeDialogSettingsSnapshot& snapshot)
        : items_(items), equipment_(equipment) {
        if (&snapshot.State() != &settings || !settings.Word(152u) || !settings.Word(168u))
            throw std::logic_error("reward discovery settings trees are not initialized");
        items_.BindDiscoveryObserver([&settings, &snapshot](std::uint32_t id) {
            snapshot.InsertTreeValue(settings, 148u, id);
        });
        try {
            equipment_.BindDiscoveryObserver([&settings, &snapshot](std::uint32_t id) {
                snapshot.InsertTreeValue(settings, 164u, id);
            });
        } catch (...) {
            items_.BindDiscoveryObserver({});
            throw;
        }
    }
    ~ChapterRewardDiscovery() {
        equipment_.BindDiscoveryObserver({});
        items_.BindDiscoveryObserver({});
    }
    ChapterRewardDiscovery(const ChapterRewardDiscovery&) = delete;
    ChapterRewardDiscovery& operator=(const ChapterRewardDiscovery&) = delete;
private:
    Inventory& items_;
    EquipmentInventory& equipment_;
};
}
