#include "core/objects/base_object_property_callbacks.h"

namespace pal4 {

std::uint32_t BaseObjectPropertyCallbacks::GetProperty(
    BaseObjectState& state,
    IBaseObjectPropertyCallbacksRuntime& runtime) {
    return runtime.GetProperty(state, 0x564u);
}

std::uint32_t BaseObjectPropertyCallbacks::Initialize(
    BaseObjectState& state, std::uint32_t property_id,
    IBaseObjectPropertyCallbacksRuntime& runtime) {
    return InitializeState(state,property_id,runtime);
}

}  // namespace pal4
