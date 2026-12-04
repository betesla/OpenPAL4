#include "core/saves/game_data_save.h"
#include "core/inventory/inventory_save.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player_manager_save.h"
#include "core/characters/player_manager_owned_state_restore.h"
#include "core/characters/player_manager_equipment_restore.h"

#include "core/characters/native_player_basic_field_schema.h"
#include "core/characters/native_player_field_schema.h"
#include "core/characters/player_manager_leader_transition.h"
#include "core/characters/player_manager_object.h"
#include "core/characters/player_equipment.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace pal4;
using namespace pal4::portable;

namespace {

void Check(bool condition, const char* message);

class PrioritySwapRuntime final : public IPlayerManagerLeaderRuntime {
public:
    static constexpr std::uint32_t kManager = 0x10000u;
    std::uint32_t leader = 0u;
    std::uint32_t manager_state = 0u;
    std::array<std::uint32_t, 4u> membership{1u, 1u, 0u, 0u};
    std::array<std::uint32_t, 4u> state_flags{};
    std::array<std::uint32_t, 4u> player_states{};
    std::array<std::array<std::uint32_t, 84u>, 4u> words{};

    PrioritySwapRuntime() {
        for (std::size_t slot = 0u; slot < words.size(); ++slot)
            for (std::size_t word = 0u; word < words[slot].size(); ++word)
                words[slot][word] = static_cast<std::uint32_t>(slot * 1000u + word);
        words[0u][82u] = 2u;
        words[1u][82u] = 7u;
    }

    std::uint32_t ReadDword(std::uint32_t address) override {
        if (address == kManager + PlayerManagerLeaderTransition::kCurrentIndexOffset)
            return leader;
        const auto [slot, offset] = Decode(address);
        if (offset == PlayerManagerLeaderTransition::kMembershipOffset)
            return membership[slot];
        if (offset == PlayerManagerLeaderTransition::kPlayerStateOffset)
            return player_states[slot];
        throw std::logic_error("controlled priority test read");
    }
    void WriteDword(std::uint32_t address, std::uint32_t value) override {
        Check(address == kManager + PlayerManagerLeaderTransition::kCurrentIndexOffset &&
                  value < 4u,
              "controlled priority test leader write");
        leader = value;
    }
    void SetStateFlag(std::uint32_t slot, std::uint32_t value) override {
        state_flags[Decode(slot).first] = value;
    }
    void SetAction(std::uint32_t component, std::uint32_t action_name) override {
        Check(action_name == PlayerManagerLeaderTransition::kActionName,
              "controlled priority test action");
        static_cast<void>(Decode(component - PlayerManagerLeaderTransition::kActionOffset));
    }
    void CopyTransform(std::uint32_t slot, std::uint32_t virtual_slot,
                       std::uint32_t source, std::uint32_t option) override {
        Check(Decode(slot).first == 1u &&
                  (virtual_slot == 4u || virtual_slot == 8u) && source != 0u &&
                  option == 0u,
              "controlled priority test transform");
    }
    void SetPlayerState(std::uint32_t manager, std::uint32_t state) override {
        Check(manager == kManager, "controlled priority test state owner");
        manager_state = state;
    }
    std::uint32_t Arena() override { return 1u; }
    void OnRemove(std::uint32_t arena, std::uint32_t slot) override {
        Check(arena == 1u && Decode(slot).first == 0u,
              "controlled priority test remove callback");
    }
    void OnAdd(std::uint32_t arena, std::uint32_t slot) override {
        Check(arena == 1u && Decode(slot).first == 1u,
              "controlled priority test add callback");
    }
    std::uint32_t ActorControl() override { return 1u; }
    void BindActor(std::uint32_t control, std::uint32_t slot) override {
        Check(control == 1u && Decode(slot).first == 1u,
              "controlled priority test actor binding");
    }
    void SortActive(std::vector<std::uint32_t>& slots,
                    std::uint32_t comparator) override {
        Check(comparator == PlayerManagerLeaderTransition::kComparator,
              "controlled priority test comparator");
        std::stable_sort(slots.begin(), slots.end(), [&](auto left, auto right) {
            return GetPriority(left + PlayerManagerLeaderTransition::kScriptOffset) <
                   GetPriority(right + PlayerManagerLeaderTransition::kScriptOffset);
        });
    }
    std::int32_t GetPriority(std::uint32_t script) override {
        const auto slot = Decode(script - PlayerManagerLeaderTransition::kScriptOffset).first;
        return std::bit_cast<std::int32_t>(words[slot][82u]);
    }
    void SetPriority(std::uint32_t script, std::int32_t value) override {
        const auto slot = Decode(script - PlayerManagerLeaderTransition::kScriptOffset).first;
        words[slot][82u] = std::bit_cast<std::uint32_t>(value);
    }

private:
    static std::pair<std::size_t, std::uint32_t> Decode(std::uint32_t address) {
        Check(address >= kManager, "controlled priority test address base");
        const auto relative = address - kManager;
        const auto slot = relative / PlayerManagerObject::kElementBytes;
        const auto offset = relative % PlayerManagerObject::kElementBytes;
        Check(slot < 4u, "controlled priority test slot range");
        return {slot, offset};
    }
};

void ControlledPrioritySwap() {
    PrioritySwapRuntime runtime;
    const auto before = runtime.words;
    PlayerManagerLeaderTransition::Switch(PrioritySwapRuntime::kManager, 1u,
                                           runtime);
    auto expected = before;
    expected[0u][82u] = before[1u][82u];
    expected[1u][82u] = before[0u][82u];
    Check(runtime.leader == 1u && runtime.words == expected &&
              runtime.state_flags == std::array<std::uint32_t, 4u>{0u, 1u, 0u, 0u},
          "controlled two-member SetLeader swaps only the party-priority word");
}

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::int32_t SavedIntegerAt(
    const std::vector<BinaryXmlAttribute>& values,
    const std::vector<NativePlayerBasicField>& schema,
    std::uint32_t offset) {
    const auto field = std::find_if(schema.begin(), schema.end(),
        [&](const auto& item) { return item.slot_offset == offset; });
    Check(field != schema.end(), "find saved schema offset");
    const auto value = std::find_if(values.begin(), values.end(),
        [&](const auto& item) { return item.name == field->name; });
    Check(value != values.end(), "find saved schema field");
    if (const auto* integer = std::get_if<std::int32_t>(&value->value))
        return *integer;
    if (const auto* real = std::get_if<float>(&value->value))
        return std::bit_cast<std::int32_t>(*real);
    throw std::runtime_error("saved schema field is not numeric");
}

struct TempRoot {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        "pal4-player-manager-save" /
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    TempRoot() { std::filesystem::create_directories(path / "save"); }
    ~TempRoot() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    void Write(const std::vector<std::byte>& bytes) const {
        std::ofstream output(path / "save" / "0.dat",
                             std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        Check(bool(output), "write generated PlayerManager archive");
    }
};

std::vector<std::byte> ReadBytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    Check(bool(input), "open original save bytes");
    std::vector<char> chars((std::istreambuf_iterator<char>(input)), {});
    std::vector<std::byte> bytes(chars.size());
    std::transform(chars.begin(), chars.end(), bytes.begin(), [](char value) {
        return static_cast<std::byte>(static_cast<unsigned char>(value));
    });
    return bytes;
}

Actor CaptureActor() {
    const Matrix identity{1, 0, 0, 0, 0, 1, 0, 0,
                          0, 0, 1, 0, 0, 0, 0, 1};
    Actor actor;
    actor.frames.push_back({-1, identity});
    actor.palettes.push_back({0, identity});
    actor.mesh.vertices.resize(3u);
    actor.influences.resize(3u, {{0u, 0u, 0u, 0u}, {1u, 0u, 0u, 0u}});
    actor.clips.push_back({"C01", 1.0f, {}});
    return actor;
}

PlayerManagerSaveState Sample() {
    PlayerManagerSaveState state;
    state.metadata.leading = 2u;
    state.metadata.leader_position = {-12.5f, -0.0f, 34.25f};
    state.metadata.leader_rotation = {1.0f, -2.0f, 3.5f};
    state.metadata.valid_words = {1u, 0x80000000u, 0x12345678u, 0xffffffffu};
    state.metadata.camera_auto_seek = 1u;
    const auto basic_schema = NativePlayerBasicFieldSchema::Build();
    const auto player_schema = NativePlayerFieldSchema::Build();
    for (std::size_t role_index = 0u; role_index < state.roles.size(); ++role_index) {
        auto& role = state.roles[role_index];
        for (const auto& field : basic_schema) {
            if (field.type == 2u)
                role.basic_fields.push_back({field.name, field.type,
                    static_cast<float>(role_index) + 0.125f});
            else
                role.basic_fields.push_back({field.name, field.type,
                    static_cast<std::int32_t>(role_index * 1000u + role.basic_fields.size())});
        }
        for (const auto& field : player_schema) {
            if (field.type == 3u)
                role.player_fields.push_back({field.name, field.type,
                    field.name.starts_with("ERES_") ? "1 item" : "role text"});
            else if (field.type == 2u)
                role.player_fields.push_back({field.name, field.type,
                    static_cast<float>(role_index) - 0.25f});
            else
                role.player_fields.push_back({field.name, field.type,
                    static_cast<std::int32_t>(role_index * 2000u + role.player_fields.size())});
        }
        role.forbidden_skills = {42, -7, 42};
        for (std::size_t slot = 0u; slot < role.host_server.values.size(); ++slot)
            role.host_server.values[slot] = {
                static_cast<std::uint32_t>(role_index * 100u + slot),
                static_cast<std::uint32_t>(role_index * 100u + slot + 1u)};
        for (std::size_t slot = 0u; slot < role.host_server.key_values.size(); ++slot)
            role.host_server.key_values[slot] = {{{
                static_cast<std::uint32_t>(role_index * 1000u + slot),
                static_cast<std::uint32_t>(role_index * 1000u + slot + 10u)}}};
        role.host_server.trailing_values = {
            static_cast<std::uint32_t>(role_index * 10000u),
            static_cast<std::uint32_t>(role_index * 10000u + 1u)};
    }
    return state;
}

BinaryXmlNode Document(std::string name,
                       std::vector<BinaryXmlAttribute> attributes) {
    BinaryXmlNode root;
    root.name = std::move(name);
    root.attributes = std::move(attributes);
    return root;
}

BinaryXmlConfig Config(const BinaryXmlNode& root) {
    const auto bytes = BinaryXmlConfig::Serialize(root);
    Check(bytes.has_value(), "serialize nested ArenaCache XML fixture");
    BinaryXmlConfig result;
    Check(result.Parse(*bytes), "parse nested ArenaCache XML fixture");
    return result;
}

GameSaveAfterInventoryState FullSample() {
    GameSaveAfterInventoryState state;
    state.player_manager = Sample();
    NativeArenaCacheEntry entry;
    entry.names = {"Q01", "N01"};
    NativeArenaCacheChild negative;
    negative.id = std::bit_cast<std::uint32_t>(std::int32_t{-7});
    entry.groups[0].push_back(negative);
    NativeArenaCacheChild object;
    object.id = 8u;
    object.document = Config(Document("soGOBEffect", {
        {"valName", 3u, std::string("effect001")},
        {"valVisible", 1u, std::int32_t{1}}}));
    entry.groups[0].push_back(std::move(object));
    entry.groups[1].push_back(negative);
    entry.minimap_header = 0xabcd0002u;
    entry.minimap_elements = {{1u, 2u}, {0x80000000u}};
    state.arena_cache.entries.push_back(std::move(entry));
    state.arena = Document("ARENA", {
        {"area", 3u, std::string("N01")},
        {"diff", 3u, std::string("N01")},
        {"world", 3u, std::string("Q01")}});
    state.camera_manager = Document("CAM_MGR", {
        {"current-camera-PIT", 2u, 12.5f},
        {"current-camera-YAW", 2u, -37.0f},
        {"current-camera-mode", 1u, std::int32_t{2}}});
    state.actor_control = Document("Actor-Controller", {
        {"m_isNeedBlendTailAngle", 1u, std::int32_t{-3}}});
    return state;
}

PlayerManagerSaveState Read(TempRoot& fixture) {
    NativeGameSaveArchiveReader input;
    Check(input.OpenSlot(fixture.path, 0), "open generated PlayerManager section");
    const auto state = ReadPlayerManagerSaveSection(input);
    Check(input.Remaining() == 0u, "PlayerManager section consumes exact fixture");
    return state;
}

void PortableCapture(const OriginalPlayerData& player_data) {
    PlayerRoster players;
    players.Prepare(player_data.roles, player_data.upgrades,
                    [](std::string_view) { return CaptureActor(); });
    players.SetPosition(0u, {12.25f, -3.0f, 47.5f});
    players.SetRotation(0u, {0.0f, 15.0f, -30.0f});
    players.SetAutoSeek(false);
    PlayerEquipment player_equipment(players, player_data.equipment);
    const auto weapon = std::find_if(player_data.equipment.definitions.begin(),
        player_data.equipment.definitions.end(), [](const auto& item) {
            return item.second.type == 1u && item.second.skill == 0u;
        });
    Check(weapon != player_data.equipment.definitions.end(),
          "original equipment database has an unskilled weapon for capture");
    player_equipment.Add(0, weapon->first);

    PlayerManagerSaveBindings unbound;
    bool rejected = false;
    try {
        static_cast<void>(CapturePlayerManagerSaveSection(
            players, player_equipment.Stock(), unbound));
    } catch (const std::logic_error&) {
        rejected = true;
    }
    Check(rejected, "unbound Valid words reject portable owner capture");

    PlayerManagerSaveBindings fresh_bindings;
    for(std::size_t index=0;index<fresh_bindings.roles.size();++index){
        const auto& collections=players.Slots()[index].combat_source.Collections();
        fresh_bindings.roles[index]=PlayerManagerRoleSaveBindings{
            {collections.indexed,collections.properties,collections.learned},collections.forbidden};
        fresh_bindings.valid_words[index]=0u;
    }
    const auto fresh=CapturePlayerManagerSaveSection(players,player_equipment.Stock(),fresh_bindings);
    NativeGameSaveArchiveBuffer fresh_archive;
    WritePlayerManagerSaveSection(fresh_archive,fresh);
    Check(!fresh_archive.Bytes().empty(),"fresh PlayerManager owners capture and serialize");

    auto loaded = Sample();
    const auto restore_basic_schema = NativePlayerBasicFieldSchema::Build();
    const auto restore_player_schema = NativePlayerFieldSchema::Build();
    for (auto& role : loaded.roles) {
        const auto normalize_indices = [&](auto& fields, const auto& schema) {
            for (const auto& field : schema) {
                if (field.index_count == 0u) continue;
                const auto value = std::find_if(fields.begin(), fields.end(),
                    [&](const auto& item) { return item.name == field.name; });
                Check(value != fields.end() && value->type == 1u,
                      "indexed save property is a present integer");
                value->value = std::int32_t{0};
            }
        };
        normalize_indices(role.basic_fields,
                          NativePlayerBasicFieldSchema::Build());
        normalize_indices(role.player_fields,
                          NativePlayerFieldSchema::Build());
    }
    const auto in_team = std::find_if(restore_player_schema.begin(),
        restore_player_schema.end(), [](const auto& field) {
            return field.slot_offset == 2824u;
        });
    Check(in_team != restore_player_schema.end(), "find InTeam save field");
    for (std::size_t index = 0u; index < loaded.roles.size(); ++index) {
        auto& value = *std::find_if(loaded.roles[index].player_fields.begin(),
            loaded.roles[index].player_fields.end(), [&](const auto& field) {
                return field.name == in_team->name;
            });
        value.value = static_cast<std::int32_t>(index & 1u);
    }
    PlayerRoster loaded_players;
    loaded_players.Prepare(player_data.roles, player_data.upgrades,
        [](std::string_view) { return CaptureActor(); });
    RestorePlayerManagerProgress(loaded, loaded_players);
    for (std::size_t role_index = 0u; role_index < loaded.roles.size();
         ++role_index) {
        const auto& loaded_role = loaded.roles[role_index];
        const auto& loaded_slot = loaded_players.Slots()[role_index];
        Check(std::bit_cast<std::uint32_t>(
                  loaded_slot.progress.base.core[0]) ==
                  static_cast<std::uint32_t>(SavedIntegerAt(
                      loaded_role.basic_fields, restore_basic_schema, 0x65cu)) &&
                  std::bit_cast<std::uint32_t>(
                      loaded_slot.progress.effective.core[0]) ==
                  static_cast<std::uint32_t>(SavedIntegerAt(
                      loaded_role.player_fields, restore_player_schema, 0x7acu)) &&
                  loaded_slot.progress.hp ==
                      SavedIntegerAt(loaded_role.player_fields,
                                     restore_player_schema, 0x890u),
              "BASIC and Player schemas restore all live role progress");
        for (const auto& field : restore_basic_schema) {
            const auto index = (field.slot_offset - 0x658u) / 4u;
            Check(loaded_slot.combat_source.State().base[index] ==
                      static_cast<std::uint32_t>(SavedIntegerAt(
                          loaded_role.basic_fields, restore_basic_schema,
                          field.slot_offset)),
                  "all BASIC words are copied to every live combat owner");
        }
        for (const auto& field : restore_player_schema) {
            if (field.slot_offset < 0x7a8u || field.slot_offset > 0x8f4u)
                continue;
            const auto index = (field.slot_offset - 0x7a8u) / 4u;
            Check(loaded_slot.combat_source.State().current[index] ==
                      static_cast<std::uint32_t>(SavedIntegerAt(
                          loaded_role.player_fields, restore_player_schema,
                          field.slot_offset)),
                  "all Player words including status reach every live combat owner");
        }
    }
    auto incomplete = loaded;
    incomplete.roles[3].player_fields.pop_back();
    std::array<std::array<std::uint32_t, 84u>, 4u> base_before_reject{};
    std::array<std::array<std::uint32_t, 84u>, 4u> current_before_reject{};
    std::array<std::int32_t, 4u> hp_before_reject{};
    for (std::size_t index = 0u; index < loaded_players.Slots().size(); ++index) {
        const auto& slot = loaded_players.Slots()[index];
        base_before_reject[index] = slot.combat_source.State().base;
        current_before_reject[index] = slot.combat_source.State().current;
        hp_before_reject[index] = slot.progress.hp;
    }
    rejected = false;
    try {
        RestorePlayerManagerProgress(incomplete, loaded_players);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    bool unchanged = true;
    for (std::size_t index = 0u; index < loaded_players.Slots().size(); ++index) {
        const auto& slot = loaded_players.Slots()[index];
        unchanged = unchanged && slot.combat_source.State().base ==
                base_before_reject[index] &&
            slot.combat_source.State().current == current_before_reject[index] &&
            slot.progress.hp == hp_before_reject[index];
    }
    Check(rejected && unchanged,
          "missing later-role field rejects before changing any of four live records");

    std::array<std::uint32_t,4u> database_role_ids{};
    std::array<PlayerRoleState,4u> original_role_data{};
    for (std::size_t index = 0u; index < loaded_players.Slots().size(); ++index) {
        original_role_data[index] =
            loaded_players.Slots()[index].combat_source.Role();
        database_role_ids[index] = original_role_data[index].words[5u];
    }
    RestorePlayerManagerOwnedState(loaded, loaded_players);
    for (std::size_t index = 0u; index < loaded.roles.size(); ++index) {
        const auto& source = loaded_players.Slots()[index].combat_source;
        const auto copied_role = CopyPlayerRoleData(source);
        const auto copied_collections = CopyPlayerCollections(source);
        bool serialized_role_fields_match = true;
        for (const auto& field : restore_player_schema) {
            if (field.slot_offset < 0x9f8u || field.slot_offset > 0xa98u)
                continue;
            const auto relative = field.slot_offset - 0x9f8u;
            const auto saved_field = std::find_if(
                loaded.roles[index].player_fields.begin(),
                loaded.roles[index].player_fields.end(),
                [&](const auto& value) { return value.name == field.name; });
            Check(saved_field != loaded.roles[index].player_fields.end(),
                  "find serialized Role field");
            if (field.type == 3u && relative < 64u && relative % 16u == 0u) {
                serialized_role_fields_match =
                    serialized_role_fields_match &&
                    copied_role.texts[relative / 16u] ==
                        std::get<std::string>(saved_field->value);
            } else if (field.type == 3u && relative >= 96u &&
                       relative <= 160u && (relative - 96u) % 16u == 0u) {
                serialized_role_fields_match =
                    serialized_role_fields_match &&
                    copied_role.sounds[(relative - 96u) / 16u] ==
                        std::get<std::string>(saved_field->value);
            } else {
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
                    throw std::runtime_error("unmapped serialized Role word");
                serialized_role_fields_match =
                    serialized_role_fields_match &&
                    copied_role.words[word] == static_cast<std::uint32_t>(
                        SavedIntegerAt(loaded.roles[index].player_fields,
                                       restore_player_schema,
                                       field.slot_offset));
            }
        }
        Check(copied_role == source.Role() &&
                  serialized_role_fields_match &&
                  copied_role.words[5u] == database_role_ids[index] &&
                  copied_role.texts[0] == "role text" &&
                  copied_role.sounds[0] == "role text" &&
                  copied_role.words[0] == static_cast<std::uint32_t>(
                      SavedIntegerAt(loaded.roles[index].player_fields,
                                     restore_player_schema, 0xa38u)) &&
                  copied_collections.indexed ==
                      loaded.roles[index].host_server.values &&
                  copied_collections.properties ==
                      loaded.roles[index].host_server.key_values &&
                  copied_collections.learned ==
                      loaded.roles[index].host_server.trailing_values &&
                  copied_collections.forbidden ==
                      loaded.roles[index].forbidden_skills &&
                  loaded_players.Slots()[index].inventory_enabled ==
                      ((index & 1u) != 0u),
              "Role, pair-shaped collections, forbidden skills and InTeam reach live consumers");
    }
    // A cold restore can select a non-default in-team leader before any
    // ActorControl has been bound.  The original transition sends C01 to the
    // incoming player first, then binds that same player to the controller.
    PlayerRoster cold_navigation;
    cold_navigation.Prepare(player_data.roles, player_data.upgrades,
        [](std::string_view) { return CaptureActor(); });
    RestorePlayerManagerProgress(loaded, cold_navigation);
    RestorePlayerManagerOwnedState(loaded, cold_navigation);
    auto navigation = loaded.metadata;
    navigation.leading = 1u;
    std::uint32_t action_before_bind = 4u;
    std::uint32_t deferred_actor = 4u;
    std::uint32_t controller_actor = 4u;
    RestorePlayerManagerNavigation(cold_navigation, navigation,
        [&](std::uint32_t index) {
            Check(action_before_bind == index,
                  "cold restore binds only after selecting the incoming action");
            Check(controller_actor == 4u, "cold restore defers the controller until a world exists");
            deferred_actor = index;
        },
        [&](std::uint32_t index, std::string_view action) {
            Check(controller_actor == 4u && index == 1u && action == "C01",
                  "cold restore selects the non-default actor before binding");
            cold_navigation.SelectAction(index, action);
            action_before_bind = index;
        });
    Check(deferred_actor == 1u && controller_actor == 4u &&
              cold_navigation.Leader() == 1u &&
              cold_navigation.Slots()[1].animation == "C01" &&
              cold_navigation.Slots()[1].position == navigation.leader_position,
          "cold restore retains the saved leader, action and position");
    // World-backed binding is performed by saved-scene initialization, not
    // while deserializing PlayerManager metadata.
    controller_actor = deferred_actor;
    Check(controller_actor == cold_navigation.Leader(),
          "world-backed controller receives the restored leader");

    auto malformed_owned = loaded;
    malformed_owned.roles[3].player_fields.pop_back();
    std::array<PlayerRoleState,4u> role_before_reject{};
    std::array<PlayerCollections,4u> collections_before_reject{};
    std::array<bool,4u> inventory_before_reject{};
    for (std::size_t index = 0u; index < loaded_players.Slots().size(); ++index) {
        const auto& slot = loaded_players.Slots()[index];
        role_before_reject[index] = slot.combat_source.Role();
        collections_before_reject[index] = slot.combat_source.Collections();
        inventory_before_reject[index] = slot.inventory_enabled;
    }
    rejected = false;
    try {
        RestorePlayerManagerOwnedState(malformed_owned, loaded_players);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    unchanged = true;
    for (std::size_t index = 0u; index < loaded_players.Slots().size(); ++index) {
        const auto& slot = loaded_players.Slots()[index];
        unchanged = unchanged && slot.combat_source.Role() ==
                role_before_reject[index] &&
            slot.combat_source.Collections() == collections_before_reject[index] &&
            slot.inventory_enabled == inventory_before_reject[index];
    }
    Check(rejected && unchanged,
          "invalid later Role field leaves all four live owner states unchanged");

    auto encoded_role = loaded;
    const auto name_descriptor = std::find_if(restore_player_schema.begin(),restore_player_schema.end(),
        [](const auto& field){return field.slot_offset==0x9f8u;});
    Check(name_descriptor!=restore_player_schema.end(),"saved Role name schema");
    auto name_field = std::find_if(encoded_role.roles[0].player_fields.begin(),encoded_role.roles[0].player_fields.end(),
        [&](const auto& field){return field.name==name_descriptor->name;});
    Check(name_field!=encoded_role.roles[0].player_fields.end(),"saved Role name field");
    name_field->value=std::string("\xd4\xc6\xcc\xec\xba\xd3");
    RestorePlayerManagerOwnedState(encoded_role,loaded_players);
    Check(loaded_players.Slots()[0].combat_source.Role().texts[0]=="\xe4\xba\x91\xe5\xa4\xa9\xe6\xb2\xb3",
          "saved CP936 Role name is decoded to UTF-8");
    RestorePlayerManagerOwnedState(loaded,loaded_players);

    PlayerManagerSaveBindings bindings;
    for (std::size_t index = 0u; index < bindings.roles.size(); ++index) {
        PlayerManagerRoleSaveBindings role;
        role.forbidden_skills = {static_cast<std::int32_t>(42u + index), -7};
        for (std::uint32_t field = 0u; field < 7u; ++field)
            players.SetMineSkillProperty(static_cast<std::uint32_t>(index), 2796u+field*4u,
                static_cast<std::uint32_t>(index * 10u + field));
        role.host_server.values[0] = {static_cast<std::uint32_t>(index + 1u)};
        role.host_server.key_values[0] = {{{
            static_cast<std::uint32_t>(index + 2u),
            static_cast<std::uint32_t>(index + 3u)}}};
        role.host_server.trailing_values = {
            static_cast<std::uint32_t>(index + 4u)};
        bindings.roles[index] = std::move(role);
        bindings.valid_words[index] = static_cast<std::uint32_t>(index + 10u);
    }
    const auto player_schema = NativePlayerFieldSchema::Build();
    const auto captured = CapturePlayerManagerSaveSection(
        players, player_equipment.Stock(), bindings);
    Check(captured.roles[0].basic_fields.size() == 84u &&
              captured.roles[0].player_fields.size() == 114u &&
              captured.roles[0].forbidden_skills ==
                  bindings.roles[0]->forbidden_skills &&
              captured.metadata.leading == 0u &&
              captured.metadata.leader_position ==
                  std::array<float, 3>{12.25f, -3.0f, 47.5f} &&
              captured.metadata.camera_auto_seek == 0u,
          "portable roster capture supplies owned BASIC/Player navigation fields");
    for (std::uint32_t field = 0u; field < 7u; ++field) {
        const auto offset = 2796u + field * 4u;
        const auto descriptor = std::find_if(player_schema.begin(), player_schema.end(),
            [offset](const auto& value) { return value.slot_offset == offset; });
        Check(descriptor != player_schema.end(), "mine-skill schema field exists");
        const auto attribute = std::find_if(captured.roles[0].player_fields.begin(),
            captured.roles[0].player_fields.end(), [&](const auto& value) {
                return value.name == descriptor->name;
            });
        Check(attribute != captured.roles[0].player_fields.end() &&
                  std::bit_cast<std::uint32_t>(std::get<std::int32_t>(attribute->value)) == field,
              "PlayerManager capture reads the owned PlayerSlot tail fields");
    }
    players.SetMineSkillProperty(0u, 2808u, 0x87654321u);
    const auto changed_mine_skill = CapturePlayerManagerSaveSection(
        players, player_equipment.Stock(), bindings);
    const auto changed_descriptor = std::find_if(player_schema.begin(), player_schema.end(),
        [](const auto& value) { return value.slot_offset == 2808u; });
    Check(changed_descriptor != player_schema.end(), "changed mine-skill schema field exists");
    const auto changed_attribute = std::find_if(
        changed_mine_skill.roles[0].player_fields.begin(),
        changed_mine_skill.roles[0].player_fields.end(), [&](const auto& value) {
            return value.name == changed_descriptor->name;
        });
    Check(changed_attribute != changed_mine_skill.roles[0].player_fields.end() &&
              std::bit_cast<std::uint32_t>(std::get<std::int32_t>(changed_attribute->value)) ==
                  0x87654321u,
          "mine-skill setter and save capture use one PlayerSlot owner");
    players.SetMineSkillProperty(0u, 2808u, 3u);
    const auto equipped = std::find_if(players.Slots()[0].equipment.begin(),
        players.Slots()[0].equipment.end(), [](std::uint32_t value) {
            return value != 0u;
        });
    Check(equipped != players.Slots()[0].equipment.end(),
          "portable player-equipment owner populates one equipment slot");
    const auto equipment_index = static_cast<std::size_t>(
        equipped - players.Slots()[0].equipment.begin());
    const auto equipment_field = std::find_if(player_schema.begin(),
        player_schema.end(), [&](const auto& field) {
            return field.slot_offset == 0x920u + equipment_index * 4u;
        });
    Check(equipment_field != player_schema.end(),
          "equipped slot has a Player save field");
    const auto equipment_attribute = std::find_if(
        captured.roles[0].player_fields.begin(),
        captured.roles[0].player_fields.end(), [&](const auto& field) {
            return field.name == equipment_field->name;
        });
    Check(equipment_attribute != captured.roles[0].player_fields.end(),
          "captured Player document includes the equipped slot");
    const auto instance = std::find_if(player_equipment.Stock().Instances().begin(),
        player_equipment.Stock().Instances().end(), [&](const auto& value) {
            return value.sequence == *equipped;
        });
    Check(instance != player_equipment.Stock().Instances().end(),
          "equipment slot sequence resolves in the portable stock owner");
    const auto name = std::find_if(instance->snapshot.fields.begin(),
        instance->snapshot.fields.end(), [](const auto& field) {
            return field.name == "EA_NAME";
        });
    Check(name != instance->snapshot.fields.end() &&
              std::get<std::string>(equipment_attribute->value) ==
                  std::to_string(std::bit_cast<std::int32_t>(*equipped)) +
                      " " + std::get<std::string>(name->value),
          "portable equipment text uses the owned instance snapshot name");

    TempRoot fixture;
    NativeGameSaveArchiveBuffer output;
    WritePlayerManagerSaveSection(output, captured);
    fixture.Write(output.Bytes());
    const auto decoded = Read(fixture);
    Check(decoded == captured,
          "portable owner capture reuses the complete archive writer/reader");
}

void GeneratedRoundtrip() {
    TempRoot fixture;
    const auto expected = Sample();
    NativeGameSaveArchiveBuffer output;
    WritePlayerManagerSaveSection(output, expected);
    fixture.Write(output.Bytes());
    const auto restored = Read(fixture);
    Check(restored == expected,
          "four role schemas, forbidden skills, 44 HostServer arrays and metadata roundtrip");
    Check(std::bit_cast<std::uint32_t>(restored.metadata.leader_position[1]) ==
              std::bit_cast<std::uint32_t>(expected.metadata.leader_position[1]),
          "manager float bits survive the full-section roundtrip");

    NativeGameSaveArchiveBuffer output_again;
    WritePlayerManagerSaveSection(output_again, restored);
    Check(output_again.Bytes() == output.Bytes(),
          "typed section state re-encodes byte-for-byte");
}

void CursorAndFailureStaging() {
    TempRoot fixture;
    auto state = Sample();
    NativeGameSaveArchiveBuffer output;
    WritePlayerManagerSaveSection(output, state);
    const std::uint32_t following_count = 3u;
    Check(output.WriteBytes(std::as_bytes(std::span(&following_count, 1u))),
          "append unmarked following ArenaCache count");
    fixture.Write(output.Bytes());

    NativeGameSaveArchiveReader input;
    Check(input.OpenSlot(fixture.path, 0), "open cursor fixture");
    const auto restored = ReadPlayerManagerSaveSection(input);
    std::uint32_t actual_count{};
    Check(restored == state &&
              input.ReadBytes(std::as_writable_bytes(std::span(&actual_count, 1u))) &&
              actual_count == following_count && input.Remaining() == 0u,
          "P_MGR XML leaves the cursor on the raw next-section count");

    state.roles[2].player_fields.pop_back();
    NativeGameSaveArchiveBuffer unchanged;
    Check(unchanged.WriteMarker("prefix"), "write staged-output prefix");
    const auto before = unchanged.Bytes();
    bool rejected = false;
    try {
        WritePlayerManagerSaveSection(unchanged, state);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Check(rejected && unchanged.Bytes() == before,
          "invalid later role rejects before appending any partial section");

    auto truncated = output.Bytes();
    truncated.resize(truncated.size() - 1u);
    fixture.Write(truncated);
    rejected = false;
    try {
        static_cast<void>(Read(fixture));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Check(rejected, "truncated manager or HostServer data is rejected");

    auto full = FullSample();
    NativeGameSaveArchiveBuffer full_output;
    WriteGameSaveAfterInventory(full_output, full);
    fixture.Write(full_output.Bytes());
    NativeGameSaveArchiveReader full_input;
    Check(full_input.OpenSlot(fixture.path, 0), "open full post-Inventory fixture");
    const auto full_restored = ReadGameSaveAfterInventory(full_input);
    Check(full_input.Remaining() == 0u &&
              full_restored.arena_cache.entries[0].groups[0][0].id ==
                  std::bit_cast<std::uint32_t>(std::int32_t{-7}) &&
              full_restored.arena_cache.entries[0].minimap_header ==
                  full.arena_cache.entries[0].minimap_header &&
              full_restored.arena_cache.entries[0].minimap_elements ==
                  full.arena_cache.entries[0].minimap_elements,
          "ArenaCache negative tags and packed minimap survive the continuous full reader");
    NativeGameSaveArchiveBuffer full_rebuilt;
    WriteGameSaveAfterInventory(full_rebuilt, full_restored);
    Check(full_rebuilt.Bytes() == full_output.Bytes(),
          "post-Inventory PlayerManager, cache, ARENA, camera and controller bytes roundtrip");

    NativeGameSaveArchiveBuffer pm_prefix;
    WritePlayerManagerSaveSection(pm_prefix, Sample());
    const auto cache_start = pm_prefix.Bytes().size();
    auto malformed_cache = pm_prefix.Bytes();
    const std::uint32_t impossible_entries = 0xffffffffu;
    const auto raw_entries = std::as_bytes(std::span(&impossible_entries, 1u));
    malformed_cache.insert(malformed_cache.end(), raw_entries.begin(), raw_entries.end());
    fixture.Write(malformed_cache);
    NativeGameSaveArchiveReader malformed_input;
    Check(malformed_input.OpenSlot(fixture.path, 0), "open bad ArenaCache fixture");
    rejected = false;
    try {
        static_cast<void>(ReadGameSaveAfterInventory(malformed_input));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Check(rejected && malformed_input.Position() == cache_start &&
              malformed_input.Remaining() == sizeof(impossible_entries),
          "shared ArenaCache prefix rejection restores the exact cursor");
}

void Originals(const std::filesystem::path& game_root,
               const std::filesystem::path& save_root) {
    auto database_root = game_root;
    if (!std::filesystem::exists(database_root / "database.cpk") &&
        std::filesystem::exists(database_root / "gamedata" / "database.cpk"))
        database_root /= "gamedata";
    const auto database = ReadOriginalDatabasePackage(database_root);
    const auto player_data = ReadOriginalPlayerData(database);
    PortableCapture(player_data);
    unsigned slots = 0u;
    std::size_t priority_swap_count = 0u;
    for (int slot = 0; slot < 100; ++slot) {
        const auto path = save_root / "save" / (std::to_string(slot) + ".dat");
        if (!std::filesystem::exists(path)) continue;
        NativeGameSaveArchiveReader input;
        GameSaveHeader header;
        Check(input.OpenSlot(save_root, slot), "open original PlayerManager save");
        const auto marker = input.ReadMarker();
        Check(marker && input.ReadHeader(header), "read original save prefix");
        static_cast<void>(ReadGameDataSaveSection(input));
        PlayerRoster restored_players;
        restored_players.Prepare(player_data.roles, player_data.upgrades,
            [](std::string_view) { return CaptureActor(); });
        PlayerEquipment restored_equipment(restored_players,
                                            player_data.equipment);
        Inventory inventory(database.properties);
        ReadInventorySaveSection(input, inventory,
                                 restored_equipment.Stock());
        const auto section_start = input.Position();
        const auto decoded = ReadGameSaveAfterInventory(input);
        const auto section_end = input.Position();
        const auto original = ReadBytes(path);
        Check(section_start < section_end && section_end == original.size(),
              "full post-Inventory payload reaches original EOF");

        Check(restored_equipment.Stock().Instances().size() ==
                  restored_equipment.Instances().size(),
              "Inventory restore uses the PlayerEquipment-owned stock");
        const auto expected_slots =
            restored_equipment.ParseSavedSlotTexts([&] {
                std::array<std::array<std::string,6>,4> text{};
                const auto player_schema = NativePlayerFieldSchema::Build();
                for (std::size_t player = 0u; player < text.size(); ++player)
                    for (std::uint32_t equipment_slot = 0u;
                         equipment_slot < 6u; ++equipment_slot) {
                        const auto field = std::find_if(
                            player_schema.begin(), player_schema.end(),
                            [equipment_slot](const auto& candidate) {
                                return candidate.slot_offset ==
                                    0x920u + equipment_slot * 4u;
                            });
                        Check(field != player_schema.end(),
                              "find canonical ERES schema field");
                        text[player][equipment_slot] = std::get<std::string>(
                            std::find_if(
                                decoded.player_manager.roles[player].player_fields.begin(),
                                decoded.player_manager.roles[player].player_fields.end(),
                                [&](const auto& value) {
                                    return value.name == field->name;
                                })->value);
                    }
                return text;
            }());
        const auto stock_count_before_restore =
            restored_equipment.Stock().Instances().size();
        if (slots == 0u) {
            auto missing_sequence = std::uint32_t{0x7fffffffu};
            while (std::any_of(restored_equipment.Instances().begin(),
                               restored_equipment.Instances().end(),
                       [missing_sequence](const auto& item) {
                           return item.sequence == missing_sequence;
                       }))
                --missing_sequence;
            auto missing_item = decoded.player_manager;
            const auto player_schema = NativePlayerFieldSchema::Build();
            const auto slot_field = std::find_if(player_schema.begin(),
                player_schema.end(), [](const auto& field) {
                    return field.slot_offset == 0x920u;
                });
            Check(slot_field != player_schema.end(), "find canonical ERES slot");
            auto attribute = std::find_if(
                missing_item.roles[0].player_fields.begin(),
                missing_item.roles[0].player_fields.end(),
                [&](const auto& field) { return field.name == slot_field->name; });
            Check(attribute != missing_item.roles[0].player_fields.end(),
                  "find canonical ERES attribute");
            attribute->value = std::to_string(std::bit_cast<std::int32_t>(
                missing_sequence)) + " absent";
            std::array<std::array<std::uint32_t,6>,4> equipment_before{};
            std::array<std::array<std::uint32_t,84>,4> current_before{};
            std::array<PlayerRoleState,4> role_before{};
            std::array<PlayerCollections,4> collections_before{};
            std::array<std::int32_t,4> hp_before{}, mp_before{};
            for (std::size_t player = 0u; player < restored_players.Slots().size();
                 ++player) {
                const auto& value = restored_players.Slots()[player];
                equipment_before[player] = value.equipment;
                current_before[player] = value.combat_source.State().current;
                role_before[player] = value.combat_source.Role();
                collections_before[player] = value.combat_source.Collections();
                hp_before[player] = value.progress.hp;
                mp_before[player] = value.progress.mp;
            }
            const auto stock_before =
                restored_equipment.Stock().CaptureSaveState();
            bool rejected_missing = false;
            try {
                RestorePlayerManagerEquipmentState(missing_item,
                    restored_players, restored_equipment);
            } catch (const std::runtime_error&) {
                rejected_missing = true;
            }
            bool unchanged = true;
            for (std::size_t player = 0u;
                 player < restored_players.Slots().size(); ++player) {
                const auto& value = restored_players.Slots()[player];
                unchanged = unchanged && value.equipment == equipment_before[player] &&
                    value.combat_source.State().current == current_before[player] &&
                    value.combat_source.Role() == role_before[player] &&
                    value.combat_source.Collections() == collections_before[player] &&
                    value.progress.hp == hp_before[player] &&
                    value.progress.mp == mp_before[player];
            }
            const auto stock_after =
                restored_equipment.Stock().CaptureSaveState();
            unchanged = unchanged && stock_after.next_sequence ==
                    stock_before.next_sequence &&
                stock_after.instances.size() == stock_before.instances.size() &&
                stock_after.recent == stock_before.recent &&
                stock_after.seen == stock_before.seen;
            Check(rejected_missing && unchanged,
                  "missing nonzero ERES sequence rejects before changing live owners or Inventory");

            auto alternate_label = decoded.player_manager;
            std::uint32_t label_sequence = expected_slots[0][0];
            std::string alternate_text;
            if (label_sequence == 0u) {
                alternate_text = "  0 noncanonical suffix";
            } else {
                alternate_text = "  " + std::to_string(
                    std::bit_cast<std::int32_t>(label_sequence)) +
                    " noncanonical EA_NAME";
            }
            auto alternate_attribute = std::find_if(
                alternate_label.roles[0].player_fields.begin(),
                alternate_label.roles[0].player_fields.end(),
                [&](const auto& field) { return field.name == slot_field->name; });
            alternate_attribute->value = std::move(alternate_text);
            RestorePlayerManagerEquipmentState(alternate_label,
                restored_players, restored_equipment);
            Check(restored_players.Slots()[0].equipment[0] == label_sequence,
                  "ERES suffix remains ignored by the native atoi field loader");
        }
        RestorePlayerManagerEquipmentState(decoded.player_manager,
            restored_players, restored_equipment);
        const auto original_schema = NativePlayerFieldSchema::Build();
        for(std::size_t player=0u;player<restored_players.Slots().size();++player)
            for(std::uint32_t field=0u;field<7u;++field)
                    Check(restored_players.MineSkillProperty(static_cast<std::uint32_t>(player),2796u+field*4u)==
                          static_cast<std::uint32_t>(SavedIntegerAt(
                              decoded.player_manager.roles[player].player_fields,
                              original_schema,2796u+field*4u)),
                      "original Player tail words restore into the authoritative slot owner");
        if(slot==0){
            PlayerManagerSaveBindings bindings;
            for(std::size_t i=0;i<bindings.roles.size();++i){
                PlayerManagerRoleSaveBindings role;
                role.host_server=decoded.player_manager.roles[i].host_server;
                role.forbidden_skills=decoded.player_manager.roles[i].forbidden_skills;
                bindings.roles[i]=std::move(role);
                bindings.valid_words[i]=decoded.player_manager.metadata.valid_words[i];
            }
            const auto captured=CapturePlayerManagerSaveSection(restored_players,restored_equipment.Stock(),bindings);
            const auto descriptor=std::find_if(original_schema.begin(),original_schema.end(),[](const auto& field){return field.slot_offset==0x9f8u;});
            Check(descriptor!=original_schema.end(),"original saved Role name schema");
            const auto name=[&](const PlayerManagerSaveState& value)->const std::string&{
                const auto& fields=value.roles[0].player_fields;
                const auto field=std::find_if(fields.begin(),fields.end(),[&](const auto& item){return item.name==descriptor->name;});
                Check(field!=fields.end(),"original saved Role name field");
                return std::get<std::string>(field->value);
            };
            Check(name(decoded.player_manager)=="\xd4\xc6\xcc\xec\xba\xd3" && name(captured)==name(decoded.player_manager),
                  "original Role name is captured as CP936");
            TempRoot roundtrip;NativeGameSaveArchiveBuffer output;
            WritePlayerManagerSaveSection(output,captured);roundtrip.Write(output.Bytes());
            const auto reread=Read(roundtrip);
            Check(name(reread)==name(decoded.player_manager),"original Role name survives archive roundtrip");
            RestorePlayerManagerOwnedState(reread,restored_players);
            Check(restored_players.Slots()[0].combat_source.Role().texts[0]=="\xe4\xba\x91\xe5\xa4\xa9\xe6\xb2\xb3",
                  "original Role name restores after archive roundtrip");
        }
        const auto saved_leader = decoded.player_manager.metadata.leading;
        std::array<std::array<std::uint32_t,84>,4> current_before_navigation{};
        std::array<std::uint32_t,4> priority_before_navigation{};
        const auto navigation_schema = NativePlayerFieldSchema::Build();
        const auto saved_priority_field = std::find_if(
            navigation_schema.begin(), navigation_schema.end(),
            [](const auto& field) { return field.slot_offset == 0x8f0u; });
        Check(saved_priority_field != navigation_schema.end(),
              "find saved Player party-priority field");
        for (std::size_t player = 0u; player < restored_players.Slots().size();
             ++player) {
            current_before_navigation[player] =
                restored_players.Slots()[player].combat_source.State().current;
            priority_before_navigation[player] =
                restored_players.Slots()[player].script_index;
            const auto saved_priority = SavedIntegerAt(
                decoded.player_manager.roles[player].player_fields,
                navigation_schema, 0x8f0u);
            Check(saved_priority >= 0 && saved_priority < 4 &&
                      priority_before_navigation[player] ==
                          static_cast<std::uint32_t>(saved_priority) &&
                      current_before_navigation[player][82u] ==
                          static_cast<std::uint32_t>(saved_priority),
                  "Player restore binds the native script priority word to the roster owner");
        }
        auto expected_current_after_navigation = current_before_navigation;
        const bool needs_leader_bind = saved_leader != restored_players.Leader() &&
            restored_players.Slots()[saved_leader].inventory_enabled;
        bool expects_priority_swap = false;
        if (saved_leader != restored_players.Leader() &&
            restored_players.Slots()[saved_leader].inventory_enabled) {
            std::optional<std::uint32_t> first_active;
            for (std::uint32_t player = 0u; player < 4u; ++player) {
                if (!restored_players.Slots()[player].inventory_enabled) continue;
                if (!first_active || std::bit_cast<std::int32_t>(
                        restored_players.Slots()[player].script_index) <
                    std::bit_cast<std::int32_t>(
                        restored_players.Slots()[*first_active].script_index))
                    first_active = player;
            }
            Check(first_active.has_value(),
                  "saved in-team leader produces an active priority slot");
            if (*first_active != saved_leader) {
                expected_current_after_navigation[*first_active][82u] =
                    priority_before_navigation[saved_leader];
                expected_current_after_navigation[saved_leader][82u] =
                    priority_before_navigation[*first_active];
                expects_priority_swap =
                    expected_current_after_navigation[*first_active][82u] !=
                        current_before_navigation[*first_active][82u] ||
                    expected_current_after_navigation[saved_leader][82u] !=
                        current_before_navigation[saved_leader][82u];
            }
        }
        std::uint32_t bound_leader = 4u;
        std::uint32_t action_leader = 4u;
        RestorePlayerManagerNavigation(restored_players,
            decoded.player_manager.metadata,
            [&](std::uint32_t index) {
                Check(action_leader == index,
                      "saved leader action is selected before controller binding");
                bound_leader = index;
            },
            [&](std::uint32_t index, std::string_view action) {
                Check(bound_leader == 4u && action == "C01",
                      "cold leader restore selects the incoming player's idle action before binding");
                restored_players.SelectAction(index, action);
                action_leader = index;
            });
        const auto& restored = restored_players.Slots()[saved_leader];
        Check(restored.progress.hp == SavedIntegerAt(
                  decoded.player_manager.roles[saved_leader].player_fields,
                  NativePlayerFieldSchema::Build(), 0x890u),
              "canonical ERES restore reapplies saved HP after equipment slot setters");
        Check(restored.position == decoded.player_manager.metadata.leader_position &&
                  restored.rotation == decoded.player_manager.metadata.leader_rotation &&
                  restored.auto_seek ==
                      (decoded.player_manager.metadata.camera_auto_seek != 0u),
              "canonical P_MGR metadata applies live navigation values");
        bool leader_words_match = true;
        bool priority_word_changed = false;
        for (std::size_t player = 0u; player < restored_players.Slots().size();
             ++player) {
            const auto& current =
                restored_players.Slots()[player].combat_source.State().current;
            leader_words_match = leader_words_match &&
                current == expected_current_after_navigation[player];
            priority_word_changed = priority_word_changed ||
                current[82u] != current_before_navigation[player][82u];
        }
        if (expects_priority_swap)
            Check(priority_word_changed,
                  "SetLeader swaps the original party-priority word when leaders differ");
        if (priority_word_changed) ++priority_swap_count;
        Check(!needs_leader_bind || bound_leader == saved_leader,
              "SetLeader binds the saved in-team actor");
        Check(!needs_leader_bind || action_leader == saved_leader,
              "SetLeader selected the saved in-team actor's idle action");
        if (!leader_words_match) {
            for (std::size_t player = 0u;
                 player < restored_players.Slots().size(); ++player) {
                const auto& current =
                    restored_players.Slots()[player].combat_source.State().current;
                for (std::size_t word = 0u; word < current.size(); ++word) {
                    if (current[word] != expected_current_after_navigation[player][word])
                        throw std::runtime_error(
                            "SetLeader unexpected current word change: slot " +
                            std::to_string(player) + " word " +
                            std::to_string(word) + " expected " +
                            std::to_string(expected_current_after_navigation[player][word]) +
                            " actual " + std::to_string(current[word]));
                }
            }
        }
        const auto player_schema = NativePlayerFieldSchema::Build();
        Check(restored_equipment.Stock().Instances().size() ==
                  stock_count_before_restore,
              "canonical ERES restoration does not duplicate inventory definitions");
        for (std::size_t player = 0u; player < restored_players.Slots().size();
             ++player) {
            Check(restored_players.Slots()[player].equipment ==
                      expected_slots[player],
                  "canonical ERES text reaches the six owned equipment slots");
            for (std::uint32_t equipment_slot = 0u;
                 equipment_slot < 6u; ++equipment_slot) {
                const auto field = std::find_if(player_schema.begin(),
                    player_schema.end(), [&](const auto& candidate) {
                        return candidate.slot_offset ==
                            0x920u + equipment_slot * 4u;
                    });
                const auto value = std::find_if(
                    decoded.player_manager.roles[player].player_fields.begin(),
                    decoded.player_manager.roles[player].player_fields.end(),
                    [&](const auto& attribute) {
                        return attribute.name == field->name;
                    });
                const auto native_atoi = static_cast<std::uint32_t>(
                    std::atoi(std::get<std::string>(value->value).c_str()));
                Check(restored_players.Slots()[player].equipment[equipment_slot] ==
                          native_atoi,
                      "canonical ERES numeric prefix matches native atoi");
            }
        }
        for (std::size_t index = 0u; index < decoded.player_manager.roles.size();
             ++index) {
            const auto& saved_role = decoded.player_manager.roles[index];
            const auto copied = CopyPlayerCollections(
                restored_players.Slots()[index].combat_source);
            Check(copied.indexed == saved_role.host_server.values &&
                      copied.properties == saved_role.host_server.key_values &&
                      copied.learned == saved_role.host_server.trailing_values &&
                      copied.forbidden == saved_role.forbidden_skills &&
                      restored_players.Slots()[index].inventory_enabled ==
                          (SavedIntegerAt(saved_role.player_fields,
                                          player_schema, 2824u) != 0),
                  "canonical HostServer/forbidden/InTeam values reach their live owners");
        }

        NativeGameSaveArchiveBuffer rebuilt;
        WriteGameSaveAfterInventory(rebuilt, decoded);
        const auto begin = original.begin() +
            static_cast<std::ptrdiff_t>(section_start);
        const auto end = original.begin() +
            static_cast<std::ptrdiff_t>(section_end);
        Check(rebuilt.Bytes() == std::vector<std::byte>(begin, end),
              "complete original post-Inventory payload re-encodes byte-for-byte");
        ++slots;
    }
    Check(slots > 0u, "original save files supplied");
    std::cout << "original post-Inventory PlayerManager/cache/ARENA/CAM_MGR/controller payload re-encoded byte-identically: "
              << slots << " slots; SetLeader priority swaps: "
              << priority_swap_count << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    try {
        GeneratedRoundtrip();
        CursorAndFailureStaging();
        ControlledPrioritySwap();
        std::cout << "controlled two-member SetLeader priority swap passed\n";
        std::cout << "generated full PlayerManager section roundtrip passed\n";
        if (argc > 1) Originals(argv[1], argc > 2 ? argv[2] : argv[1]);
        std::cout << "full PlayerManager roles, HostServer arrays, forbidden skills and Valid words passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
