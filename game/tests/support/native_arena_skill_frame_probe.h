#pragma once
#include "core/scene/native_arena_skill_manager_owner.h"
#include "core/scene/native_world_asset.h"
#include "core/objects/native_game_arena_manager_owner.h"
#include <cstdint>
#include <functional>
namespace pal4::test {
void VerifyNativeArenaSkillFrame(NativeArenaSkillManagerOwner& owner, IEffectHandleContentRuntime& content,
    NativeGameArenaManagerOwner& arena, NativeWorldAsset& world, std::uint32_t record,
    const std::function<void()>& restore_states);
}
