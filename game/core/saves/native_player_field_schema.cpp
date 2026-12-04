#include "core/characters/native_player_field_schema.h"

#include "core/session/game_data_resource_names.h"
#include "core/session/game_data_role_field_names.h"
#include "core/session/game_data_role_registry.h"
#include "core/resources/game_database_static_text.h"
#include "core/scripting/script_binding_catalog.h"

#include <algorithm>
#include <stdexcept>

namespace pal4 {
namespace {

class RoleRuntime final : public IGameDataRoleRegistryRuntime {
public:
    void InitializeGlobalStorage(std::uint32_t) override {}
    void RegisterGlobalCleanup(std::uint32_t) override {}
    void CleanupGlobalStorage(std::uint32_t) override {}
    std::string ErrorSuffix() override { return {}; }
    std::string SourceName(const std::uint32_t address) override {
        if (const auto name = GameDataRoleFieldNames::NameAt(address))
            return std::string(*name);
        if (const auto name = GameDatabaseStaticText::NameAt(address))
            return std::string(*name);
        throw std::out_of_range("PAL4 Player Role source field name " +
                                std::to_string(address));
    }
    void AppendField(std::vector<GameDataFieldDescriptor>& fields,
                     GameDataFieldDescriptor field) override {
        fields.push_back(std::move(field));
    }
    void Sort(std::vector<GameDataFieldDescriptor>& fields) override {
        std::sort(fields.begin(), fields.end(),
                  [](const auto& left, const auto& right) {
                      return left.name < right.name;
                  });
    }
};

class ScriptRuntime final : public IScriptBindingCatalogRuntime {
public:
    void InitializeStorage(std::uint32_t) override {}
    void RegisterCleanup(std::uint32_t) override {}
    std::string ResolveName(const ScriptBindingName& source) override {
        if (source.kind == ScriptBindingNameKind::Literal)
            return source.literal;
        const auto address = source.source +
            source.index * (source.kind == ScriptBindingNameKind::EnumItem
                                ? 16u : source.stride);
        auto name = GameDataResourceNames::NameAt(address);
        if (!name) name = GameDatabaseStaticText::NameAt(address);
        if (!name) throw std::out_of_range("PAL4 Player script field name");
        return std::string(*name) + (source.suffix ? source.suffix : "");
    }
};

std::string NameAt(const std::uint32_t address, const bool database) {
    const auto name = database ? GameDatabaseStaticText::NameAt(address) :
                                 GameDataResourceNames::NameAt(address);
    if (!name) throw std::out_of_range("PAL4 Player field name");
    return std::string(*name);
}

std::uint32_t ScriptWordIndex(const ScriptBindingSpec& binding) {
    const auto index = binding.callback_index;
    switch (binding.getter_callback) {
    case 0x4a09c0u: return 85u;
    case 0x4543a0u: return 86u + index;
    case 0x588da0u: return 94u + index;
    case 0x588e70u: return 98u + index;
    case 0x588cf0u: return 104u + index;
    case 0x588de0u: return 110u + index;
    case 0x588c60u: return 116u + index;
    case 0x588e60u: return 121u + index;
    case 0x588e10u: return 127u + index;
    case 0x588dd0u: return 134u + index;
    case 0x588e30u: return 136u + index;
    case 0x588d60u: return 146u + index;
    case 0x588c00u: return 151u + index;
    case 0x588d40u: return 158u;
    case 0x588dc0u: return 159u;
    case 0x588e50u: return 160u;
    case 0x588c90u: return 161u;
    case 0x588d30u: return 162u;
    case 0x588db0u: return 163u;
    case 0x588e40u: return 164u;
    case 0x588c80u: return 165u;
    case 0x588d20u: return 166u;
    case 0x4bb640u: return 167u;
    case 0x4bb620u: return 168u;
    default: throw std::out_of_range("PAL4 Player script getter");
    }
}

}  // namespace

std::vector<NativePlayerBasicField> NativePlayerFieldSchema::Build() {
    const auto basic = NativePlayerBasicFieldSchema::Build();
    std::vector<NativePlayerBasicField> fields;
    for (const auto& binding : ScriptBindings()) {
        const auto basic_name = binding.name == "ROLE_RACE"
                                    ? "RACE"
                                    : binding.name == "CombatPosition"
                                          ? "COMBAT_POSITION"
                                          : binding.name.c_str();
        const auto original = std::find_if(
            basic.begin(), basic.end(), [&](const auto& field) {
                return field.name == basic_name;
            });
        if (original == basic.end())
            throw std::out_of_range("PAL4 Player script field " + binding.name);
        auto field = *original;
        field.name = binding.name;
        field.slot_offset = 0x654u + ScriptWordIndex(binding) * 4u;
        fields.push_back(std::move(field));
    }

    RoleRuntime runtime;
    GameDataRoleRegistry role;
    for (const auto& field : role.Initialize(runtime)) {
        fields.push_back({field.name,
                          field.kind == GameDataFieldKind::text ? 3u : 1u,
                          0x9f8u + field.offset, field.source_count});
    }
    for (std::uint32_t index = 0u; index < 6u; ++index)
        fields.push_back({NameAt(0x8ee578u + index * 16u, false), 3u,
                          0x920u + index * 4u});
    for (std::uint32_t index = 0u; index < 7u; ++index)
        fields.push_back({NameAt(0x8ef3a8u + index * 16u, true), 1u,
                          2796u + index * 4u});
    fields.push_back({"InTeam", 1u, 2824u});
    std::sort(fields.begin(), fields.end(),
              [](const auto& left, const auto& right) {
                  return left.name < right.name;
              });
    return fields;
}

std::vector<ScriptBindingSpec> NativePlayerFieldSchema::ScriptBindings() {
    ScriptRuntime runtime;
    ScriptBindingCatalog catalog;
    return catalog.Initialize(runtime);
}

}  // namespace pal4
