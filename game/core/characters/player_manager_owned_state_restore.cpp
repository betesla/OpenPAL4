#include "core/characters/player_manager_owned_state_restore.h"

#include "core/characters/native_player_field_schema.h"
#include "core/base/gbk.h"

#include <algorithm>
#include <bit>
#include <set>
#include <stdexcept>

namespace pal4::portable {
namespace {

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool Matches(const BinaryXmlAttribute& value, std::uint32_t type) {
    if (value.type != type) return false;
    switch (type) {
    case 1u: return std::holds_alternative<std::int32_t>(value.value);
    case 2u: return std::holds_alternative<float>(value.value);
    case 3u: return std::holds_alternative<std::string>(value.value);
    default: return false;
    }
}

const BinaryXmlAttribute& FieldAt(
    const PlayerRoleSaveState& role,
    const std::vector<NativePlayerBasicField>& schema,
    std::uint32_t offset) {
    const auto descriptor = std::find_if(schema.begin(), schema.end(),
        [offset](const auto& field) { return field.slot_offset == offset; });
    Require(descriptor != schema.end(), "saved Player owner offset is not in schema");
    const auto value = std::find_if(role.player_fields.begin(),
        role.player_fields.end(), [&](const auto& attribute) {
            return attribute.name == descriptor->name;
        });
    Require(value != role.player_fields.end() &&
                Matches(*value, descriptor->type),
            "saved Player owner field is missing or mistyped");
    return *value;
}

void ValidateRole(const PlayerRoleSaveState& role,
                  const std::vector<NativePlayerBasicField>& schema) {
    Require(role.player_fields.size() == schema.size(),
            "saved Player owner field set is incomplete");
    std::set<std::string> seen;
    for (const auto& value : role.player_fields)
        Require(seen.insert(value.name).second,
                "saved Player owner has duplicate attributes");
    for (const auto& field : schema) {
        const auto found = std::find_if(role.player_fields.begin(),
            role.player_fields.end(), [&](const auto& value) {
                return value.name == field.name;
            });
        Require(found != role.player_fields.end() && Matches(*found, field.type),
                "saved Player owner schema does not match the field registry");
        if (field.type == 1u && field.index_count != 0u) {
            const auto value = std::get<std::int32_t>(found->value);
            Require(value >= 0 &&
                        static_cast<std::uint32_t>(value) < field.index_count,
                    "saved Player owner enum index is outside its registered range");
        }
    }
    constexpr std::size_t kMaximumCollectionEntries = 1'000'000u;
    for (const auto& values : role.host_server.values)
        Require(values.size() <= kMaximumCollectionEntries,
                "saved HostServer value array exceeds the supported bound");
    for (const auto& pairs : role.host_server.key_values)
        Require(pairs.size() <= kMaximumCollectionEntries,
                "saved HostServer pair array exceeds the supported bound");
    Require(role.host_server.trailing_values.size() <= kMaximumCollectionEntries &&
                role.forbidden_skills.size() <= kMaximumCollectionEntries,
            "saved Player collection exceeds the supported bound");
}

PlayerRoleState RestoreRole(const PlayerRoleState& original,
                            const PlayerRoleSaveState& saved,
                            const std::vector<NativePlayerBasicField>& schema) {
    auto restored = original;
    std::size_t text_count = 0u;
    std::size_t sound_count = 0u;
    std::size_t scalar_count = 0u;
    for (const auto& field : schema) {
        const auto offset = field.slot_offset;
        if (offset < 0x9f8u || offset > 0xa98u) continue;
        const auto relative = offset - 0x9f8u;
        const auto& value = FieldAt(saved, schema, offset);
        if (field.type == 3u) {
            const auto text = DecodeGbk(std::get<std::string>(value.value));
            if (relative < 64u && relative % 16u == 0u) {
                restored.texts[relative / 16u] = text;
                ++text_count;
            } else if (relative >= 96u && relative <= 160u &&
                       (relative - 96u) % 16u == 0u) {
                restored.sounds[(relative - 96u) / 16u] = text;
                ++sound_count;
            } else {
                throw std::runtime_error("saved Role text offset is not represented");
            }
            continue;
        }
        Require(field.type == 1u, "saved Role scalar has an unsupported type");
        std::size_t word{};
        if (relative >= 64u && relative <= 76u && relative % 4u == 0u)
            word = (relative - 64u) / 4u;
        else if (relative == 80u)
            word = 4u;
        else if (relative == 88u)
            word = 6u;
        else if (relative == 92u)
            word = 7u;
        else
            throw std::runtime_error("saved Role word offset is not represented");
        restored.words[word] = std::bit_cast<std::uint32_t>(
            std::get<std::int32_t>(value.value));
        ++scalar_count;
    }
    Require(text_count == restored.texts.size() &&
                sound_count == restored.sounds.size() && scalar_count == 7u,
            "saved Role schema does not cover the portable Role owner");
    return restored;
}

PlayerCollections RestoreCollections(const PlayerRoleSaveState& role) {
    PlayerCollections restored;
    restored.indexed = role.host_server.values;
    restored.properties = role.host_server.key_values;
    restored.learned = role.host_server.trailing_values;
    restored.forbidden = role.forbidden_skills;
    return restored;
}

bool RestoreInventoryEnabled(const PlayerRoleSaveState& role,
                             const std::vector<NativePlayerBasicField>& schema) {
    const auto& field = FieldAt(role, schema, 2824u);
    return std::bit_cast<std::uint32_t>(
               std::get<std::int32_t>(field.value)) != 0u;
}

std::array<std::optional<std::uint32_t>,7> RestoreMineSkillWords(
    const PlayerRoleSaveState& role,
    const std::vector<NativePlayerBasicField>& schema) {
    std::array<std::optional<std::uint32_t>,7> result{};
    for (std::uint32_t field = 0u; field < result.size(); ++field) {
        const auto& value = FieldAt(role, schema, 2796u + field * 4u);
        result[field] = std::bit_cast<std::uint32_t>(
            std::get<std::int32_t>(value.value));
    }
    return result;
}

}  // namespace

void RestorePlayerManagerOwnedState(const PlayerManagerSaveState& state,
                                   PlayerRoster& players) {
    if (!players.Prepared() || players.GraphicsSuspended())
        throw std::logic_error("Player role restore requires a live prepared roster");
    const auto schema = NativePlayerFieldSchema::Build();
    std::array<PlayerSavedOwnerState,4> staged;
    for (std::size_t index = 0u; index < staged.size(); ++index) {
        const auto& saved = state.roles[index];
        ValidateRole(saved, schema);
        const auto& source = players.Slots()[index].combat_source;
        staged[index].role = RestoreRole(source.Role(), saved, schema);
        staged[index].collections = RestoreCollections(saved);
        staged[index].mine_skill_words = RestoreMineSkillWords(saved, schema);
        staged[index].inventory_enabled = RestoreInventoryEnabled(saved, schema);
    }
    players.RestoreSavedOwnerState(staged);
}

void RestorePlayerManagerRoleState(const PlayerManagerSaveState& state,
                                   PlayerRoster& players) {
    if (!players.Prepared() || players.GraphicsSuspended())
        throw std::logic_error("Player role restore requires a live prepared roster");
    const auto schema = NativePlayerFieldSchema::Build();
    std::array<PlayerSavedOwnerState,4> staged;
    for (std::size_t index = 0u; index < staged.size(); ++index) {
        const auto& saved = state.roles[index];
        ValidateRole(saved, schema);
        const auto& source = players.Slots()[index].combat_source;
        staged[index].role = RestoreRole(source.Role(), saved, schema);
        staged[index].collections = source.Collections();
        staged[index].mine_skill_words = RestoreMineSkillWords(saved, schema);
        staged[index].inventory_enabled = RestoreInventoryEnabled(saved, schema);
    }
    players.RestoreSavedOwnerState(staged);
}

void RestorePlayerManagerCollections(const PlayerManagerSaveState& state,
                                     PlayerRoster& players) {
    if (!players.Prepared() || players.GraphicsSuspended())
        throw std::logic_error("Player collection restore requires a live prepared roster");
    const auto schema = NativePlayerFieldSchema::Build();
    std::array<PlayerSavedOwnerState,4> staged;
    for (std::size_t index = 0u; index < staged.size(); ++index) {
        const auto& saved = state.roles[index];
        ValidateRole(saved, schema);
        const auto& source = players.Slots()[index].combat_source;
        staged[index].role = source.Role();
        staged[index].collections = RestoreCollections(saved);
        staged[index].mine_skill_words = players.Slots()[index].mine_skill_words;
        staged[index].inventory_enabled = players.Slots()[index].inventory_enabled;
    }
    players.RestoreSavedOwnerState(staged);
}

}  // namespace pal4::portable
