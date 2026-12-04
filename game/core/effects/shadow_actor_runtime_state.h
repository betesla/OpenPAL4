#pragma once
#include "core/characters/actor_runtime_state.h"
#include "core/effects/portable_shadow_light.h"
namespace pal4::portable {
// Explicit coordinated resource checkpoint. Borrowed bind matrices identify
// the original main-pose binding; no animation producer or native handle lives here.
struct ShadowActorRuntimeState {
    std::uint32_t version{1};
    ActorRuntimeState actor;
    ShadowLightRuntimeState light;
    std::vector<Matrix> borrowed_bind_frames;
    bool operator==(const ShadowActorRuntimeState&)const=default;
};
}
