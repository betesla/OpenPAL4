#pragma once
#include "core/characters/pal_actor_control.h"
namespace pal4 {
// IDA 4240C0. The caller supplies movement/UI/effect owners.
template<class Runtime>
void ApplyActorControlModeConditional(PalActorControlState& state,
    std::uint32_t mode,Runtime& runtime) {
    const auto actor=state.words[1];
    if(!actor)return;
    if(state.words[195]) {
        runtime.SetModeParameters(state.words.data()+23,0,actor);
        if(const auto frame=runtime.FindMovementFrame())runtime.UpdateCharacterMovementState(frame);
    } else {
        runtime.SetModeParameters(state.words.data()+23,mode,actor);
        runtime.UpdateGameStateAndUi(state,actor);
    }
}
}
