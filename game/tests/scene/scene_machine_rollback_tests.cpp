#include "core/resources/binary_xml_config.h"
#include "core/scene/gob_machine_inventory.h"
#include "core/characters/actor_playback.h"
#include "core/inventory/equipment_inventory.h"
#include "core/inventory/inventory.h"
#include "core/objects/object_memory.h"
#include "core/characters/player_equipment.h"
#include "core/scene/scene_machine.h"

#include <array>
#include <bit>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace pal4;
using namespace pal4::portable;

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::logic_error(message);
}
[[noreturn]] void Unexpected() { throw std::logic_error("unexpected MO003 service"); }

struct NoInventoryConditions final : IGobMachineInventoryRuntime {
    std::uint32_t MachineConfigNode(std::uint32_t) override { Unexpected(); }
    std::uint32_t FindCondition(std::uint32_t, std::uint32_t) override { Unexpected(); }
    std::int32_t ReadConditionInt(std::uint32_t, std::string_view, std::int32_t) override { Unexpected(); }
    std::uint32_t FindInventoryItem(std::int32_t, std::uint32_t) override { Unexpected(); }
    std::int32_t ItemCount(std::uint32_t) override { Unexpected(); }
    bool CreateHintWindow() override { Unexpected(); }
    std::string PropertyName(std::int32_t) override { Unexpected(); }
    std::string InventoryItemName(std::uint32_t) override { Unexpected(); }
    std::string FormatGameHint(std::uint32_t, std::string_view, std::int32_t) override { Unexpected(); }
    void RemoveInventoryItem(std::int32_t, std::int32_t) override { Unexpected(); }
    void ShowHint(std::string_view, float, float, float, std::uint32_t, std::uint32_t) override { Unexpected(); }
};

constexpr std::array start_position{
    std::bit_cast<float>(3311864126u), std::bit_cast<float>(3260443971u),
    std::bit_cast<float>(3287392381u)};
constexpr std::array start_rotation{
    std::bit_cast<float>(1118905500u), std::bit_cast<float>(1110365464u),
    std::bit_cast<float>(1135739214u)};
constexpr float target_y = std::bit_cast<float>(3260968260u);

BinaryXmlNode Task(int kind, float seconds) {
    BinaryXmlNode node;
    node.name = "PAL4-GOMTask-[ 0 ]";
    node.attributes = {{"PAL4_GOMTask_type", 1, std::int32_t(kind)},
        {"PAL4_GOMTask_wait_mode", 1, std::int32_t(1)},
        {"PAL4_GOMTask_wait_time", 2, 0.f},
        {"PAL4_GOMTask_expt_time", 2, seconds}};
    return node;
}

BinaryXmlNode MachineConfig() {
    // Task fields and float bit patterns from Q04C/GameObjs.gob, MO003.
    auto start = Task(16, 0.f);
    constexpr std::array position_names{"PAL4_GOMTask_start_posX", "PAL4_GOMTask_start_posY",
        "PAL4_GOMTask_start_posZ"};
    constexpr std::array rotation_names{"PAL4_GOMTask_start_rotX", "PAL4_GOMTask_start_rotY",
        "PAL4_GOMTask_start_rotZ"};
    for (unsigned axis = 0; axis < 3; ++axis) {
        start.attributes.push_back({position_names[axis], 2, start_position[axis]});
        start.attributes.push_back({rotation_names[axis], 2, start_rotation[axis]});
    }
    auto move = Task(0, 1.5f);
    move.attributes.insert(move.attributes.end(), {
        {"PAL4_GOMTask_move_target_X", 2, start_position[0]},
        {"PAL4_GOMTask_move_target_Y", 2, target_y},
        {"PAL4_GOMTask_move_target_Z", 2, start_position[2]},
        {"PAL4_GOMTask_move_sound_name", 3, std::string{}},
        {"PAL4_GOMTask_move_sound_time", 1, std::int32_t(-1)},
        {"PAL4_GOMTask_move_effect_name", 3, std::string{}},
        {"PAL4_GOMTask_move_effect_time", 1, std::int32_t(-1)}});
    BinaryXmlNode list;
    list.name = "PAL4_GameObject-machine-tasks";
    list.children = {start, move, Task(6, 0.f)};
    BinaryXmlNode machine;
    machine.name = "PAL4_GameObject-machine";
    machine.attributes = {{"PAL4_GameObject-machine-repeat", 1, std::int32_t(0)}};
    machine.children.push_back(std::move(list));
    return machine;
}
}

int main() {
    ObjectMemory memory;
    const PropertyCatalog properties;
    const EquipmentCatalog definitions;
    Inventory inventory(properties);
    EquipmentInventory equipment(definitions);
    NoInventoryConditions conditions;
    Actor actor;
    const Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    actor.frames.push_back({-1, identity});
    actor.clips.push_back({"Idle", 1.f, {{0, {{0.f, {0, 0, 0, 1}, {0, 0, 0}}}}}});
    const auto absent = [](std::string_view) -> std::optional<std::vector<std::uint8_t>> { return {}; };
    ActorPlayback playback(actor, "G", absent);
    const auto config = MachineConfig();
    const MachineRewardServices reward{
        [](auto) -> bool { Unexpected(); }, [](auto) -> bool { Unexpected(); },
        [](auto) -> std::string_view { Unexpected(); }, [](auto) -> std::string_view { Unexpected(); },
        [](auto) -> std::string_view { Unexpected(); }, [](auto) { Unexpected(); },
        []() -> std::uint32_t { Unexpected(); }, [](auto...) { Unexpected(); },
        [](auto) -> bool { Unexpected(); }, [](auto) { Unexpected(); }};
    for(const bool animated:{true,false}){
        SceneMachine machine(memory, animated?"MO003":"static-machine");
        if(animated)machine.BindPlayback(playback,1);
        machine.FinalizeAnimation();
        Check(machine.Read(0x1dcu+19u*4u)==1u &&
              machine.Read(0x1dcu+17u*4u)==0u,"Machine load sets pause/restart with or without TAB");
        machine.Write(0x198, std::bit_cast<std::uint32_t>(std::int32_t(-1)));
        std::vector<float> y;
        std::vector<std::array<float, 3>> rotations;
        machine.BindTasks(config, inventory, equipment, conditions, reward,
            {"Q04", "Q04C", [](auto) { Unexpected(); },
                [&](auto pose) { y.push_back(pose[1]); },
                [&](auto rotation) { rotations.push_back(rotation); }},
            {[](float) {}, {}, {}, [] { Unexpected(); }, []() -> std::uint32_t { Unexpected(); }});
        Check(machine.Trigger() == 1 && machine.Read(0x260) == 3, "MO003 primary sequence");
        bool saw_reverse = false;
        bool saw_helper_restart = false;
        for (unsigned frame = 0; frame < 180; ++frame) {
            machine.Advance(.05f);
            saw_reverse |= machine.Read(0x270) == 3;
            if (saw_reverse && rotations.size() >= 2 && machine.Read(0x260) == 3) {
                saw_helper_restart = true;
                break;
            }
        }
        Check(saw_reverse && saw_helper_restart && !machine.Failed(),
              "MO003 rollback and helper rebuilt the primary queue");
        Check(rotations == std::vector{start_rotation, start_rotation}, "authored and reverse Start rotation");
        Check(!y.empty() && y.front() == start_position[1] && y.back() == start_position[1],
              "MO003 starts and rolls back to authored Y");
        bool saw_midpoint = false;
        bool saw_target = false;
        for (auto current : y) {
            saw_midpoint |= current < start_position[1] && current > target_y;
            saw_target |= std::abs(current - target_y) < .001f;
        }
        Check(saw_midpoint && saw_target, "Move0 interpolated to actual authored endpoint");
        for (unsigned axis = 0; axis < 3; ++axis) {
            Check(std::bit_cast<float>(machine.Read(0xac + axis * 4)) == start_position[axis] &&
                  std::bit_cast<float>(machine.Read(0x288 + axis * 4)) == start_position[axis] &&
                  std::bit_cast<float>(machine.Read(0x294 + axis * 4)) == start_rotation[axis],
                  "canonical Machine position and saved rollback transform");
        }
        machine.SetVisible(0, [](auto value) { Check(value == 0, "Machine visibility"); });
        Check(machine.Read(0x260) == 0 && machine.Read(0x270) == 0 && machine.Read(0x27c) == 0,
              "Machine visibility cleared both task queues");
        std::ostringstream report;
        machine.WriteReport(report);
        Check(report.str().find("\"live\":0") != std::string::npos, "retired all Machine task owners");
    }
    Check(memory.AllocationCount() == 0, "destroyed Machine and owned storage");
}
