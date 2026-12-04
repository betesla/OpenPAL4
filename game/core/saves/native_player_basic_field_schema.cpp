#include "core/characters/native_player_basic_field_schema.h"

#include "core/session/game_data_property_collection_runtime.h"
#include "core/session/game_data_race_registry.h"
#include "core/session/game_data_resource_names.h"
#include "core/session/game_data_structure_registry.h"
#include "core/resources/game_database_static_text.h"

#include <algorithm>
#include <stdexcept>

namespace pal4 {
namespace {

class SchemaRuntime final : public IGameDataPropertyCollectionRuntime,
                            public IGameDataStructureRegistryRuntime {
public:
    void InitializeStorage(std::uint8_t, std::uint8_t) override {}
    void InitializeGlobalStorage() override {}
    void RegisterCleanup() override {}
    void RegisterGlobalCleanup() override {}
    void CleanupStorage() override {}
    void CleanupGlobalStorage() override {}
    void ResetTemporaryName(std::uint8_t) override {}
    void ReleaseTemporaryName() override {}
    void AppendRecord(const GameDataProperty&) override {}
    std::string ErrorSuffix() override { return {}; }
    std::string SourceName(const std::uint32_t address) override {
        if (const auto name = GameDataResourceNames::NameAt(address))
            return std::string(*name);
        if (const auto name = GameDatabaseStaticText::NameAt(address))
            return std::string(*name);
        throw std::out_of_range("PAL4 BASIC source field name " +
                                std::to_string(address));
    }
    void Sort(std::vector<GameDataProperty>& entries) override {
        std::sort(entries.begin(), entries.end(),
                  [](const auto& left, const auto& right) {
                      return left.name < right.name;
                  });
    }
    void SeedCollection(std::vector<GameDataProperty>& entries) override {
        GameDataRaceRegistry race;
        (void)race.Initialize(0u, 0u, *this);
        entries = race.Records();
    }
};

}  // namespace

std::vector<NativePlayerBasicField> NativePlayerBasicFieldSchema::Build() {
    SchemaRuntime runtime;
    GameDataStructureRegistry registry;
    const auto& properties = registry.Initialize(runtime);
    std::vector<NativePlayerBasicField> fields;
    fields.reserve(properties.size());
    for (const auto& property : properties) {
        fields.push_back({
            property.name,
            property.kind == GameDataPropertyKind::text ? 2u : 1u,
            0x658u + property.id, property.source_count});
    }
    return fields;
}

}  // namespace pal4
