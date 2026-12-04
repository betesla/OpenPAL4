#pragma once
#include "core/characters/actor.h"
#include <functional>
#include <memory>

namespace pal4::portable {
struct SceneNpcState;
class SceneObjectResource;
class RestoredSceneObjectResource;
struct SceneObjectGraphicsRuntimeState;
// Reuse the existing Clump/root/world resource boundary. The collection index
// identifies the CPU NPC; state.actor identifies its actual arena model.
using NpcSceneResourceFactory=std::function<std::shared_ptr<SceneObjectResource>(
    std::size_t,const SceneNpcState&,const Actor&)>;
using NpcSceneResourceRestoreFactory=std::function<std::shared_ptr<RestoredSceneObjectResource>(
    std::size_t,const SceneNpcState&,const Actor&,const Matrix&)>;
// The CPU NPC owns this canonical prefix. The complete factory must adopt it
// while preparing the actual main/shadow/world candidate, without replay.
using NpcSceneCompleteResourceRestoreFactory=std::function<std::shared_ptr<RestoredSceneObjectResource>(
    std::size_t,const SceneNpcState&,const Actor&,const Matrix&,
    std::span<std::uint32_t>,const SceneObjectGraphicsRuntimeState&)>;
}
