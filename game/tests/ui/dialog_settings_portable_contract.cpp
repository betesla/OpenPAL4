#include "core/effects/dialog_manager_settings.h"
#include "core/saves/native_dialog_settings_file_reader.h"
#include "core/saves/native_dialog_settings_file_writer.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/session/reward_discovery.h"
#include "core/characters/player_equipment.h"
#include <filesystem>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 2) throw std::invalid_argument("expected an empty test directory");
    const std::filesystem::path directory(argv[1]);
    pal4::DialogManagerState original;
    pal4::NativeDialogSettingsSnapshot source;
    pal4::NativeDialogSettingsFileReader reader(directory, source);
    pal4::DialogManagerSettings::Load(original, reader);
    if (&source.State() != &original) throw std::logic_error("settings state was copied");
    pal4::portable::PropertyCatalog items;
    pal4::portable::PropertyDefinition item; item.id = 100u; item.name = "item";
    items.emplace(item.id, item);
    pal4::portable::EquipmentCatalog definitions;
    pal4::portable::EquipmentDefinition definition; definition.id = 200u; definition.type = 1u;
    for (const auto* name : {"EA_NAME", "EA_DESCRIPTION", "EA_LING_INFO", "EA_EF1", "EA_MODEL",
                             "EA_TEXTURE", "EA_EF2", "EA_LING_NAME", "EA_LHAND", "EA_RHAND", "EA_EF3"})
        definition.fields.push_back({name, 2u, std::string{}});
    definitions.definitions.emplace(definition.id, definition);
    pal4::portable::Inventory inventory(items);
    pal4::portable::EquipmentInventory equipment(definitions);
    {
        pal4::portable::ChapterRewardDiscovery binding(inventory, equipment, original, source);
        inventory.Add(100u, 1);
        inventory.Add(100u, 1);
        (void)equipment.Acquire(200u);
    }
    if (inventory.Count(100u) != 2u || equipment.Instances().size() != 1u)
        throw std::logic_error("reward acquisition failed");
    pal4::NativeDialogSettingsFileWriter writer(directory, source);
    pal4::DialogManagerSettings::Save(original, writer);

    pal4::DialogManagerState loaded;
    pal4::NativeDialogSettingsSnapshot restored;
    pal4::NativeDialogSettingsFileReader second(directory, restored);
    pal4::DialogManagerSettings::Load(loaded, second);
    if (&restored.State() != &loaded || loaded.Word(160u) != 1u ||
        loaded.Word(176u) != 1u || restored.NodeValue(restored.FirstNode(loaded, 148u)) != 100u ||
        restored.NodeValue(restored.FirstNode(loaded, 164u)) != 200u)
        throw std::logic_error("settings tree round trip failed");
}
