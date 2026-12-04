#include "core/characters/monster_behavior_manager.h"

#include <algorithm>

namespace pal4 {

void MonsterBehaviorManager::ClearHistoryRecord(std::uint32_t record, IMonsterPursuitEntryRuntime& runtime) {
    if (runtime.ReleaseNativeHistoryRecord(record)) return;
    const auto data = runtime.ReadDword(record + 4u);
    if (data != 0u) {
        const auto reference = runtime.ReadByte(data - 1u);
        if (reference == 0u || reference == 0xffu)
            runtime.FreeStringStorage(record, data - 1u, runtime.ReadDword(record + 12u) + 2u);
        else
            runtime.WriteByte(data - 1u, static_cast<std::uint8_t>(reference - 1u));
    }
    for (auto offset : {4u, 8u, 12u}) runtime.WriteDword(record + offset, 0u);
}

std::uint32_t MonsterBehaviorManager::ClearTransientArrays(MonsterBehaviorManagerState& state, IMonsterPursuitEntryRuntime& runtime) {
    auto& words = state.words;
    words[0x718u / 4u] = words[0x714u / 4u];
    const auto begin = words[0x724u / 4u], end = words[0x728u / 4u];
    for (auto record = begin; record != end; record += 16u) ClearHistoryRecord(record, runtime);
    words[0x728u / 4u] = begin;
    return end;
}

std::uint32_t MonsterBehaviorManager::SetStateAndCleanup(MonsterBehaviorManagerState& state,
    std::uint32_t address, std::uint32_t argument, IMonsterPursuitEntryRuntime& runtime) {
    auto& words = state.words;
    const auto current = words[0x6e0u / 4u];
    if (current == 1u || current == 2u) return current;
    words[0x6e0u / 4u] = 1u;
    words[0x6e8u / 4u] = words[0xacu / 4u];
    words[0x6ecu / 4u] = words[0xb0u / 4u];
    words[0x6f0u / 4u] = words[0xb4u / 4u];
    words[0x6fcu / 4u] = words[0x6f8u / 4u];
    words[0x6e4u / 4u] = argument;
    (void)ClearTransientArrays(state, runtime);
    ScriptEventProcessorState processor{};
    const auto first = words.begin() + kProcessorOffset / 4u;
    std::copy_n(first, processor.words.size(), processor.words.begin());
    (void)ScriptEventProcessor::ClearEvents(processor, runtime.ProcessorRuntime());
    std::copy(processor.words.begin(), processor.words.end(), first);
    runtime.CleanupScriptObjectCollection(address + kScriptOffset);
    (void)ScriptEventProcessor::SetFlag24(processor, 0u);
    std::copy(processor.words.begin(), processor.words.end(), first);
    const auto result = runtime.SelectAnimation(address + 0x170u, "Z02");
    return result != 0u ? result : runtime.SelectAnimation(address + 0x170u, "C03");
}
} // namespace pal4
