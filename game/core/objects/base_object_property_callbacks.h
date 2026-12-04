#pragma once

#include <array>
#include <cstdint>

#include "core/objects/base_object_lifecycle.h"

namespace pal4 {

class IBaseObjectPropertyCallbacksRuntime {
public:
    virtual ~IBaseObjectPropertyCallbacksRuntime() = default;
    [[nodiscard]] virtual std::uint32_t GetProperty(
        BaseObjectState&, std::uint32_t) { return 0u; }
    virtual void RegisterCountCallback(BaseObjectState&, std::uint32_t) {}
    virtual void RegisterByIndexCallback(BaseObjectState&, std::uint32_t) {}
    virtual void RegisterByIdCallback(BaseObjectState&, std::uint32_t) {}
    virtual void RegisterActiveCallback(BaseObjectState&, std::uint32_t) {}
    [[nodiscard]] virtual std::array<std::uint32_t, 3> ConvertZeroToInt64() {
        return {};
    }
    [[nodiscard]] virtual std::uint32_t SetInitialProperty(
        BaseObjectState&, std::uint32_t, std::uint32_t,
        std::uint32_t, const std::array<std::uint32_t, 3>&,
        std::uint32_t, std::uint32_t) { return 0u; }
};

class BaseObjectPropertyCallbacks final {
public:
    // Same game policy for a canonical BaseObject or a borrowed resource-prefix
    // view. The view reads its real +DC field; no copied BaseObject is required.
    template<class State,class Runtime>
    [[nodiscard]] static std::uint32_t InitializeState(
        State& state,std::uint32_t property_id,Runtime& runtime) {
        (void)runtime.GetProperty(state,0x564u);
        runtime.RegisterCountCallback(state,0x564u);
        runtime.RegisterByIndexCallback(state,0x564u);
        runtime.RegisterByIdCallback(state,0x564u);
        runtime.RegisterActiveCallback(state,0x564u);
        const auto property_bits=state.Read(0xdcu);
        const auto converted=runtime.ConvertZeroToInt64();
        return runtime.SetInitialProperty(state,0x564u,property_id,
                                         0x41873333u,converted,0u,property_bits);
    }
    // IDA 0x4441a0.
    [[nodiscard]] static std::uint32_t Initialize(
        BaseObjectState& state, std::uint32_t property_id,
        IBaseObjectPropertyCallbacksRuntime& runtime);
    // IDA 0x444220.
    [[nodiscard]] static std::uint32_t GetProperty(
        BaseObjectState& state,
        IBaseObjectPropertyCallbacksRuntime& runtime);
};

}  // namespace pal4
