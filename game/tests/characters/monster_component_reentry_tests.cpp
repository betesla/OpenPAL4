#include "core/characters/monster_behavior_manager.h"
#include "core/characters/monster_behavior_definition.h"
#include "core/characters/monster_behavior_tasks.h"
#include "core/characters/monster_object_members.h"
#include "core/characters/monster_encounter_storage.h"
#include "core/objects/object_memory.h"
#include "core/scene/scene_data.h"

#include <array>
#include <cstddef>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace pal4;
using namespace pal4::portable;

namespace {

void Check(bool value) {
    if (!value) throw std::runtime_error("monster component re-entry contract failed");
}

template<class F>
void Reject(F&& operation) {
    bool rejected{};
    try { operation(); }
    catch (const std::exception&) { rejected = true; }
    Check(rejected);
}

void Integer(BinaryXmlNode& node, std::string name, std::int32_t value) {
    node.attributes.push_back({std::move(name), 1u, value});
}

BinaryXmlConfig Document(BinaryXmlNode root) {
    const auto bytes = BinaryXmlConfig::Serialize(root);
    Check(bytes.has_value());
    BinaryXmlConfig config;
    Check(config.Parse(*bytes));
    return config;
}

BinaryXmlNode Choice() {
    BinaryXmlNode choice;
    choice.name = "choice";
    Integer(choice, "MSTINFO_Behavior_ObjectType", 1);
    Integer(choice, "MSTINFO_Behavior_ObjectProportion", 100);
    Integer(choice, "MSTINFO_Behavior_ObjectWaitMode", 1);
    return choice;
}

SceneMonster Monster(bool with_child) {
    SceneMonster record;
    record.name = with_child ? "reentry" : "no-child";
    record.resource = "401";
    record.position = {10.f, 2.f, 30.f};
    record.rotation = {0.f, 45.f, 0.f};
    BinaryXmlNode root;
    root.name = "MSTINFO_Behavior";
    if (with_child) {
        BinaryXmlNode group;
        group.name = "group";
        Integer(group, "MSTINFO_Behavior_GroupMode", 0);
        group.children.push_back(Choice());
        root.children.push_back(std::move(group));
    }
    record.behavior = Document(std::move(root));
    return record;
}

struct ActionFactory final : IMonsterBehaviorActionFactory {
    ObjectMemory* storage{};
    std::size_t expected_release_allocations{};
    std::function<void()> on_release;
    unsigned releases{};
    bool release_saw_cleared_events{};
    bool active{};

    struct Action final : IMonsterBehaviorAction {
        ActionFactory& owner;
        bool live{true};
        explicit Action(ActionFactory& factory) : owner(factory) {}
        void Enter() override { owner.active = true; }
        bool Active() const override { return live; }
        void SetActive(bool value) override { live = value; }
        void Update(float) override {}
        bool Complete() const override { return false; }
        void Release() noexcept override {
            if (owner.storage)
                owner.release_saw_cleared_events =
                    owner.storage->AllocationCount() == owner.expected_release_allocations;
            if (owner.on_release) owner.on_release();
            owner.active = false;
            ++owner.releases;
        }
    };

    bool Supports(std::int32_t kind) const override { return kind >= 0 && kind < 4; }
    std::unique_ptr<IMonsterBehaviorAction> Create(std::int32_t) override {
        return std::make_unique<Action>(*this);
    }
};

struct Owner {
    ObjectMemory storage;
    MonsterBehaviorManagerState state{};
    BinaryXmlNode memory;
    ActionFactory factory;
    std::unique_ptr<MonsterObjectMembers> members;

    explicit Owner(SceneMonster& record)
        : factory(), members() {
        factory.storage = &storage;
        members = std::make_unique<MonsterObjectMembers>(state, 0x10000u, storage,
            factory, ReadMonsterBehaviorDefinition(record.behavior), memory, [] { return 0u; });
        members->InitializeComponent(record);
    }
    void Close(MonsterEncounterStorage* encounter = nullptr) {
        if (encounter) encounter->Close();
        members->Close();
        Check(storage.AllocationCount() == 0);
    }
};

std::uint32_t ProcessorEventBegin(const MonsterBehaviorManagerState& state) {
    return state.words[MonsterBehaviorManager::kProcessorOffset / 4u + 1u];
}

std::uint32_t ProcessorEventEnd(const MonsterBehaviorManagerState& state) {
    return state.words[MonsterBehaviorManager::kProcessorOffset / 4u + 2u];
}

void RetainedSourceReentry() {
    auto record = Monster(true);
    Owner owner(record);
    const auto source = owner.members->SourceToken();
    const auto child = owner.members->BehaviorChildToken();
    Check(source && child && owner.state.words[0x654u / 4u] == source);
    Check(owner.storage.ReadDword(source + 0x48u) != 0u);
    Check(ProcessorEventBegin(owner.state) != ProcessorEventEnd(owner.state));

    Check(owner.members->Tasks().Start(ReadMonsterBehaviorDefinition(record.behavior)));
    owner.members->Tasks().Advance(0.f);
    Check(owner.members->Tasks().TaskCount() == 1u && !owner.members->Tasks().Ready());

    MonsterEncounterStorage encounter(owner.state, owner.storage);
    encounter.AddName("prior-target");
    const auto history_begin = owner.state.words[0x724u / 4u];
    const auto history_end = owner.state.words[0x728u / 4u];
    Check(history_end == history_begin + 16u);
    owner.factory.expected_release_allocations = owner.storage.AllocationCount() - 1u;

    std::vector<std::uint32_t> dispatched;
    auto dispatch = [&](std::uint32_t slot, const std::array<float, 3>& value) {
        dispatched.push_back(slot);
        if (slot == 4u) Check(value == record.position);
        else if (slot == 8u) Check(value == record.rotation);
        else Check(false);
    };
    unsigned released_history{};
    auto release_history = [&](std::uint32_t address) {
        ++released_history;
        return encounter.ReleaseHistoryRecord(address);
    };

    const auto allocations = owner.storage.AllocationCount();
    Check(owner.members->ReplaceComponent(source, true, dispatch, release_history) == history_end);
    Check(owner.members->SourceToken() == source && owner.members->BehaviorChildToken() == child);
    Check(owner.state.words[0x654u / 4u] == source && owner.state.words[0x6d0u / 4u] == child);
    Check(owner.factory.releases == 1u && owner.factory.release_saw_cleared_events);
    Check(owner.members->Tasks().Ready() && owner.members->Tasks().TaskCount() == 0u);
    Check(ProcessorEventBegin(owner.state) != ProcessorEventEnd(owner.state));
    Check(dispatched == std::vector<std::uint32_t>{4u, 8u});
    Check(released_history == 1u && encounter.Names().empty());
    Check(owner.storage.AllocationCount() + 1u == allocations);

    const auto empty_history_begin = owner.state.words[0x724u / 4u];
    Check(owner.members->ReplaceComponent(source, true, dispatch, release_history) == empty_history_begin);
    Check(owner.members->SourceToken() == source && owner.members->BehaviorChildToken() == child);
    Check(owner.members->Tasks().Ready() && owner.members->Tasks().TaskCount() == 0u);
    Check(ProcessorEventBegin(owner.state) != ProcessorEventEnd(owner.state));
    Check(dispatched == std::vector<std::uint32_t>{4u, 8u, 4u, 8u});
    Check(released_history == 1u && owner.factory.releases == 1u);
    encounter.Close();
    owner.members->Close();
    Check(owner.storage.AllocationCount() == 0u);
}

void LegitimateEmptyRoot() {
    auto record = Monster(false);
    Owner owner(record);
    const auto source = owner.members->SourceToken();
    Check(source && owner.members->BehaviorChildToken() == 0u);
    Check(owner.state.words[0x6d0u / 4u] == 0u);

    unsigned dispatched{};
    auto dispatch = [&](std::uint32_t, const std::array<float, 3>&) { ++dispatched; };
    auto no_history = [](std::uint32_t) { return false; };
    Check(owner.members->ReplaceComponent(source, false, dispatch, no_history) == 0u);
    Check(owner.members->SourceToken() == source && owner.members->BehaviorChildToken() == 0u);
    Check(owner.state.words[0x654u / 4u] == source && owner.state.words[0x6d0u / 4u] == 0u);
    Check(owner.members->Tasks().Ready() && owner.members->Tasks().TaskCount() == 0u);
    Check(dispatched == 0u && ProcessorEventBegin(owner.state) == ProcessorEventEnd(owner.state));
    owner.Close();
}

void FailedDispatchIsNotRetried() {
    auto record = Monster(true);
    Owner owner(record);
    const auto source = owner.members->SourceToken();
    Check(source && owner.members->BehaviorChildToken());
    owner.members->Tasks().Start(ReadMonsterBehaviorDefinition(record.behavior));
    owner.members->Tasks().Advance(0.f);
    Check(owner.members->Tasks().TaskCount() == 1u);

    MonsterEncounterStorage encounter(owner.state, owner.storage);
    encounter.AddName("retained-until-failed-dispatch");
    owner.factory.expected_release_allocations = owner.storage.AllocationCount() - 1u;
    unsigned dispatch_calls{};
    auto fail_position = [&](std::uint32_t slot, const std::array<float, 3>&) {
        ++dispatch_calls;
        if (slot == 4u) throw std::runtime_error("injected position dispatch failure");
    };
    unsigned history_calls{};
    auto release_history = [&](std::uint32_t address) {
        ++history_calls;
        return encounter.ReleaseHistoryRecord(address);
    };

    Reject([&] { owner.members->ReplaceComponent(source, true, fail_position, release_history); });
    Check(owner.members->SourceToken() == 0u && owner.members->BehaviorChildToken() == 0u);
    Check(owner.factory.releases == 1u && owner.factory.release_saw_cleared_events);
    Check(owner.members->Tasks().Ready() && owner.members->Tasks().TaskCount() == 0u);
    Check(dispatch_calls == 1u && history_calls == 0u);
    Reject([&] { owner.members->ReplaceComponent(source, true, fail_position, release_history); });
    Check(dispatch_calls == 1u && history_calls == 0u && owner.factory.releases == 1u);
    encounter.Close();
    owner.members->Close();
    Check(owner.storage.AllocationCount() == 0u);
}

} // namespace

int main() {
    try {
        RetainedSourceReentry();
        LegitimateEmptyRoot();
        FailedDispatchIsNotRetried();
        std::cout << "retained MST source re-entry, ordered cleanup/dispatch, empty-root, and failure contracts passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
