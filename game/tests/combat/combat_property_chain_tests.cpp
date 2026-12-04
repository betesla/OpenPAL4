#include "core/characters/native_player_field_schema.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_property_chain.h"
#include "core/characters/original_player_data.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
struct Events final : ICombatLiveStatEvents {
    std::size_t changes{};
    void MirrorCurrentStat4(std::int32_t) override { ++changes; }
    void HealthStateChanged(std::int32_t, std::int32_t) override { ++changes; }
    void BecameAlive() override { ++changes; }
    void CurrentStatChanged(std::uint32_t, std::int32_t, std::int32_t) override { ++changes; }
};
std::size_t FieldIndex(const std::vector<pal4::NativePlayerBasicField>& fields,
                       std::string_view name) {
    const auto it = std::find_if(fields.begin(), fields.end(), [&](const auto& field) {
        return field.name == name;
    });
    if (it == fields.end()) throw std::runtime_error("missing event field in schema");
    return static_cast<std::size_t>(it - fields.begin());
}
std::size_t BindingIndex(const std::vector<pal4::ScriptBindingSpec>& fields,
                         std::string_view name) {
    const auto it = std::find_if(fields.begin(), fields.end(), [&](const auto& field) {
        return field.name == name;
    });
    if (it == fields.end()) throw std::runtime_error("missing event binding in schema");
    return static_cast<std::size_t>(it - fields.begin());
}
void CheckForward(const pal4::ScriptForwardResult& result) {
    Check(result.eax == 0u && !result.has_st0, "base notification did not preserve empty result");
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path root(argv[1]);
        const auto database = ReadOriginalDatabasePackage(root);
        const auto combat_data = ReadOriginalCombatData(database);
        const auto player_data = ReadOriginalPlayerData(database);
        auto source = std::make_shared<ArenaSource>(root);
        PlayerRoster players;
        players.Prepare(player_data.roles, player_data.upgrades, [&](std::string_view model) {
            return source->ReadOriginalActorResource(
                "gamedata\\PALActor\\" + std::string(model) + "\\", model, {}, true);
        });

        Events events;
        const auto& slot = players.Slots()[0];
        CombatPlayerModel player(slot, {}, slot.role.Text("RA_MODEL"), events);
        CombatMonsterModel monster(combat_data, 2501, 0u);
        (void)monster.BindStats(events);
        CombatActorRegistry registry;
        const auto player_id = registry.Register(player);
        const auto monster_id = registry.Register(monster);

        const auto basic = pal4::NativePlayerBasicFieldSchema::Build();
        const auto bindings = pal4::NativePlayerFieldSchema::ScriptBindings();
        const std::array<std::uint32_t, 4u> arguments{11u, 12u, 13u, 14u};
        {
            CombatPropertyChainOwner player_chain(registry, player_id);
            CombatPropertyChainOwner monster_chain(registry, monster_id);
            Check(registry.BorrowCount(player_id) == 1u && registry.BorrowCount(monster_id) == 1u,
                  "property owner did not lease actual actors");
            Check(player_chain.ActorImage() != 0u && monster_chain.ActorImage() != 0u &&
                  player_chain.PropertyRoot() != 0u && monster_chain.PropertyRoot() != 0u,
                  "actual actor did not receive a property root");
            Check(player_chain.PropertyCount() == 9 && monster_chain.PropertyCount() == 9,
                  "constructor-created base property count differs");
            const auto verify_state_queries = [](const CombatPropertyChainOwner& chain,
                                                 const PlayerActorState& state) {
                Check(chain.Query244() == state.current[74] &&
                      chain.Query252() == state.current[75] &&
                      chain.Query268() == state.current[77] &&
                      chain.QueryActionState() == state.current[80],
                      "property state virtuals diverged from live actor image");
            };
            verify_state_queries(player_chain, player.ActorState());
            verify_state_queries(monster_chain, monster.ActorState());
            Check(player_chain.QueryAiType()==player.ActorState().current[83u] &&
                  monster_chain.QueryAiType()==monster.ActorState().current[83u],
                  "base AI type differs from live actor image");
            const auto* ai_type=monster.InitialProperties().Find("AI_TYPE");
            Check(ai_type && std::holds_alternative<std::uint32_t>(*ai_type) &&
                  monster_chain.QueryAiType()==std::get<std::uint32_t>(*ai_type),
                  "Monster AI type differs from original record");
            Check(player_chain.QueryAttackFactor(4u)==std::bit_cast<float>(player.ActorState().current[65u]) &&
                  monster_chain.QueryAttackFactor(4u)==std::bit_cast<float>(monster.ActorState().current[65u]),
                  "base attack factor differs from live actor image");
            CheckForward(player_chain.Forward28(player_id, std::span(arguments).first(1)));
            CheckForward(monster_chain.Forward32(monster_id, std::span(arguments).first(1)));
            CheckForward(player_chain.Forward96(player_id, arguments));
            CheckForward(player_chain.Forward100(player_id, arguments));
            CheckForward(player_chain.Forward104(player_id, arguments));
            CheckForward(player_chain.Forward108(player_id, arguments));
            player_chain.ClearPrimaryStatuses();
            Check(player_chain.PropertyCount()==9 && player_chain.AllowsAction(0),
                  "primary status cleanup did not restore the owned base property");
            player_chain.ClearPrimaryStatuses();

            const auto water = FieldIndex(basic, "EASA_WATER_IMMUNITY");
            const auto water_offset = (basic[water].slot_offset - 0x658u) / 4u;
            const auto monster_state = monster.ActorState();
            const auto* water_source = monster.InitialProperties().Find("EASA_WATER_IMMUNITY");
            Check(water_source != nullptr, "original Monster water-immunity field missing");
            const auto expected_water = basic[water].type == 2u
                ? std::get<float>(*water_source)
                : static_cast<float>(std::get<std::uint32_t>(*water_source));
            Check((basic[water].type == 2u
                  ? std::bit_cast<float>(monster_state.current[water_offset])
                  : static_cast<float>(std::bit_cast<std::int32_t>(monster_state.current[water_offset]))) ==
                  expected_water,
                  "Monster model did not retain original water-immunity property");
            Check(monster_chain.ReadEventAttribute(monster_id,
                  1000u + static_cast<std::uint32_t>(water)) == expected_water,
                  "water-immunity query did not read actual Monster model state");

            const auto hp = FieldIndex(basic, "CA_HP");
            Check(monster_chain.ReadEventAttribute(monster_id,
                  1000u + static_cast<std::uint32_t>(hp)) ==
                  static_cast<float>(monster.CurrentStat(7u)),
                  "CA_HP query did not read actual Monster current HP");
            const auto mp = FieldIndex(basic, "CA_MP");
            Check(player_chain.ReadEventAttribute(player_id,
                  1000u + static_cast<std::uint32_t>(mp)) ==
                  static_cast<float>(player.CurrentStat(9u)),
                  "CA_MP query did not read actual Player current MP");
            const auto hp_binding = BindingIndex(bindings, "CA_HP");
            const auto mp_binding = BindingIndex(bindings, "CA_MP");
            const auto hp_result = monster_chain.WriteEventAttribute(
                monster_id, 2000u + static_cast<std::uint32_t>(hp_binding),
                std::bit_cast<std::uint32_t>(17.75f));
            Check(hp_result == 17 && monster.CurrentStat(7u) == 17,
                  "CA_HP setter bypassed native float-to-int conversion/model health path");
            const auto mp_result = monster_chain.WriteEventAttribute(
                monster_id, 2000u + static_cast<std::uint32_t>(mp_binding),
                std::bit_cast<std::uint32_t>(5.75f));
            Check(mp_result == 5 && monster.CurrentStat(9u) == 5,
                  "CA_MP cost setter did not update actual Monster MP");
            const auto player_hp = player_chain.WriteEventAttribute(
                player_id, 2000u + static_cast<std::uint32_t>(hp_binding),
                std::bit_cast<std::uint32_t>(81.75f));
            const auto player_mp = player_chain.WriteEventAttribute(
                player_id, 2000u + static_cast<std::uint32_t>(mp_binding),
                std::bit_cast<std::uint32_t>(4.75f));
            Check(player_hp == 81 && player.CurrentStat(7u) == 81 &&
                  player_mp == 4 && player.CurrentStat(9u) == 4,
                  "Player HP/MP event setters bypassed the real model");
            Check(events.changes >= 2u, "stat writes bypassed actual model events");
            const auto state_word = player_chain.ReadActorStateWord(player_id, 2u);
            Check(state_word == player.ActorState().current[63u],
                  "native actor scalar did not map to the modeled current word");
            player_chain.WriteActorStateWord(player_id, 2u, state_word);
            bool unsupported_write = false;
            try { player_chain.WriteActorStateWord(player_id, 2u, state_word ^ 1u); }
            catch (const std::logic_error&) { unsupported_write = true; }
            Check(unsupported_write, "unmodeled actor-state mutation was accepted");

            (void)player_chain.CreateStatus(1u, 1u);
            verify_state_queries(player_chain, player.ActorState());
            Check(player_chain.QueryStat(1u)==player.ActorState().current[2u] && player_chain.QueryStat(8u)==8u,
                  "status chain did not forward indexed stat query");
            Check(player_chain.QueryCurrentStat(7u)==std::bit_cast<std::uint32_t>(player.CurrentStat(7u)),
                  "status chain did not forward current HP query");
            Check(player_chain.AllowsNormalAttack() && player_chain.AllowsDamage(0),
                  "normal attack property gates did not traverse the owned chain");
            Check(!player_chain.AllowsAction(0) && player_chain.AllowsCommand(1, 3) &&
                  player_chain.PropertyCount() == 1,
                  "EAST_B1 status did not use native action/count slots");
            (void)player_chain.CreateStatus(1u, 2u);
            verify_state_queries(player_chain, player.ActorState());
            Check(player_chain.AllowsAction(0) && !player_chain.AllowsCommand(1, 3) &&
                  player_chain.AllowsCommand(1, 2),
                  "EAST_B2 status did not use native command filter");
            (void)player_chain.CreateStatus(1u, 3u);
            verify_state_queries(player_chain, player.ActorState());
            Check(player_chain.AllowsAction(0) && !player_chain.AllowsCommand(1, 2) &&
                  player_chain.AllowsCommand(1, 3),
                  "EAST_B3 status did not use native command filter");
            (void)player_chain.CreateStatus(1u, 4u);
            verify_state_queries(player_chain, player.ActorState());
            Check(player_chain.QueryAiType()==player.ActorState().current[83u],
                  "stacked status chain did not forward AI type");
            Check(player_chain.QueryAttackFactor(4u)==std::bit_cast<float>(player.ActorState().current[65u]),
                  "stacked status chain did not forward attack factor");
            Check(player_chain.QueryStat(1u)==player.ActorState().current[2u],
                  "stacked status chain did not forward indexed stat query");
            Check(!player_chain.AllowsAction(0) && player_chain.AllowsCommand(1, 1),
                  "EAST_B4 status did not retain native action behavior");
            (void)monster.SetCurrentStat(7u, 0);
            verify_state_queries(monster_chain, monster.ActorState());
            Check(monster_chain.Query268() == 3u, "state virtual did not observe live death state");
            const auto state_binding=BindingIndex(bindings,"EAST_E");
            unsigned cleaned{};
            const auto reset=monster_chain.WriteEventAttribute(monster_id,
                2000u+static_cast<std::uint32_t>(state_binding),std::bit_cast<std::uint32_t>(0.f),
                [&](std::uint32_t group){Check(group==43u && monster_chain.Query268()==0u,"conditional cleanup order/group differs");++cleaned;});
            Check(reset==0 && cleaned==1u && monster_chain.Query268()==0u,"health reset did not clean group43 exactly once");

            CheckForward(player_chain.Forward28(player_id, std::span(arguments).first(1)));
            CheckForward(player_chain.Forward32(player_id, std::span(arguments).first(1)));
            CheckForward(player_chain.Forward36(player_id, std::span(arguments).first(2)));
            CheckForward(player_chain.Forward40(player_id, std::span(arguments).first(2)));
            CheckForward(player_chain.Forward52(player_id, std::span(arguments).first(2)));
            CheckForward(player_chain.Forward56(player_id, std::span(arguments).first(2)));
            CheckForward(player_chain.Forward64(player_id, std::span(arguments).first(2)));
            CheckForward(player_chain.Forward68(player_id, std::span(arguments).first(3)));
            CheckForward(player_chain.Forward84(player_id, std::span(arguments).first(1)));
            CheckForward(player_chain.Forward88(player_id, std::span(arguments).first(1)));
            CheckForward(player_chain.Forward104(player_id, arguments));
            CheckForward(player_chain.Forward108(player_id, arguments));
            bool unsupported = false;
            try { (void)monster_chain.CreateStatus(1u, 5u); }
            catch (const std::logic_error&) { unsupported = true; }
            Check(unsupported, "unsupported populated status variant was accepted");
            unsupported = false;
            try { (void)player_chain.Forward104(monster_id, arguments); }
            catch (const std::out_of_range&) { unsupported = true; }
            Check(unsupported, "property chain dispatched for a foreign actor");
            bool argument_error = false;
            try { (void)monster_chain.Forward108(monster_id, std::span(arguments).first(3)); }
            catch (const std::invalid_argument&) { argument_error = true; }
            Check(argument_error, "invalid forwarding argument count accepted");
            bool lease_blocks_retirement = false;
            try { registry.Unregister(player_id); }
            catch (const std::logic_error&) { lease_blocks_retirement = true; }
            Check(lease_blocks_retirement, "live property owner did not pin actor lifetime");
        }
        Check(registry.BorrowCount(player_id) == 0u && registry.BorrowCount(monster_id) == 0u,
              "property nodes or actor leases were not retired");
        registry.Unregister(player_id);
        registry.Unregister(monster_id);
        std::cout << "M01 Combat property chain and real model attributes passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
