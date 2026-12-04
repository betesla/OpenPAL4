#pragma once
#include "core/characters/actor.h"
#include "core/characters/actor_runtime_state.h"
#include <functional>
namespace pal4::portable {
enum class ActorRootOperation { identity,scale,rotate,translate,update_objects,
    matrix_translate,matrix_rotate,transform };
enum class ActorRootCombine : unsigned { replace=0,post=2 };
struct ActorRootEvent {
    ActorRootOperation operation;
    std::array<float,3> vector{};
    unsigned axis{};
    float angle{};
    ActorRootCombine combine{ActorRootCombine::post};
    // Public FrameTransform operand, including its original type flags.
    ActorMatrixState transform{};
};
// Returns modelling only. Querying LTM here would change original cache order.
// matrix_* writes do not notify Frame or change spatial revision; the producer
// must emit the original later update_objects event before consuming new LTMs.
using ActorRootConsumer=std::function<Matrix(const ActorRootEvent&)>;
// Reuse the existing game's Frame-only rebuilding sequence. Bounds remain with
// their actual resource owner; this is not a replacement bounds initializer.
Matrix RebuildActorRootFrame(const ActorRootConsumer&,std::array<float,3> position,
                            std::array<float,3> rotation,std::array<float,3> scale,
                            bool update_objects=true);
}
