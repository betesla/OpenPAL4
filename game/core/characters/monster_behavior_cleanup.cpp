#include "core/characters/monster_behavior_manager.h"
#include <algorithm>
namespace pal4 {
// Original431B90, shared by native PC and portable scene owners. Only its
// actual processor, task, transform and history services belong to this API.
std::uint32_t MonsterBehaviorManager::CleanupBuffers(
    MonsterBehaviorManagerState& state,std::uint32_t address,
    bool notify,IMonsterBehaviorCleanupRuntime& runtime){
    const auto source=state.words[0x654/4];
    if(source){
        ScriptEventProcessorState processor{};
        const auto first=state.words.begin()+kProcessorOffset/4;
        std::copy_n(first,processor.words.size(),processor.words.begin());
        (void)ScriptEventProcessor::ClearEvents(processor,runtime.ProcessorRuntime());
        std::copy(processor.words.begin(),processor.words.end(),first);
        runtime.CleanupScriptObjectCollection(address+kScriptOffset);
        (void)ScriptEventProcessor::SetFlag24(processor,0);
        std::copy(processor.words.begin(),processor.words.end(),first);
        state.words[0x704/4]=0;
        if(notify)runtime.DispatchComponentField(address,4,source+0x18);
        state.words[0x6d0/4]=0;
    }
    for(const auto offset:{0x6e0u,0x730u,0x734u,0x738u})state.words[offset/4]=0;
    return ClearTransientArrays(state,runtime);
}
}
