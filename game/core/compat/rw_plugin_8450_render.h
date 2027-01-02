#pragma once

#include "core/compat/rw_plugin_8450.h"
#include <bit>

namespace pal4::detail {

// The compatibility entry points dispatch every access through the runtime.
// A fixed-layout backend can instead bind the Atomic words once. Keep the
// read points, dispatch order and original floating-point operations shared.
struct Atomic8450Words {
    std::uint32_t atomic;
    IRwPlugin8450Runtime& runtime;
    std::uint32_t Read(std::uint32_t offset) const {
        return runtime.ReadWord(atomic + offset);
    }
    void Write(std::uint32_t offset, std::uint32_t value) const {
        runtime.WriteWord(atomic + offset, value);
    }
};

template<class Words>
std::uint32_t PluginData8450(const RwPlugin8450State& state, const Words& words) {
    if (state.atomic_offset <= 0 || state.engine_offset <= 0)
        return 0;
    return words.Read(static_cast<std::uint32_t>(state.atomic_offset));
}

template<class Runtime, class Words>
double DistanceToCamera8450(std::uint32_t atomic, Runtime& runtime, const Words& words) {
    if (words.Read(76) & 2u)
        runtime.ResyncAtomic(atomic);
    const auto object_transform = runtime.ObjectTransform(words.Read(4));
    const auto center = runtime.CalculatePosition(atomic + 28, object_transform);
    const auto read_position = [&] {
        if constexpr (requires { runtime.CameraReader8450(); }) {
            return runtime.CameraReader8450();
        } else {
            const auto camera = runtime.ReadWord(runtime.EngineBase());
            const auto transform = runtime.ObjectTransform(runtime.ReadWord(camera + 4));
            return [&runtime, transform](std::uint32_t i) {
                return std::bit_cast<float>(runtime.ReadWord(transform + 48 + 4 * i));
            };
        }
    }();
    std::array<float, 3> delta{};
    for (std::uint32_t i = 0; i < 3; ++i) {
        const auto camera_position = read_position(i);
        delta[i] = static_cast<float>(
            static_cast<double>(center[i]) - camera_position);
    }
    return runtime.ApproximateMagnitude(delta);
}

template<class Runtime, class Words>
std::uint32_t RenderAtomic8450(std::uint32_t atomic, const RwPlugin8450State& state,
                               Runtime& runtime, const Words& words) {
    const auto engine_data = runtime.EngineBase() +
                             static_cast<std::uint32_t>(state.engine_offset);
    if (runtime.ReadWord(engine_data + 4)) {
        const double distance = DistanceToCamera8450(atomic, runtime, words);
        const double limit = std::bit_cast<float>(runtime.ReadWord(engine_data));
        const auto plugin_flags = static_cast<std::uint32_t>(state.atomic_offset) + 8;
        if (distance >= limit) {
            words.Write(plugin_flags, 0);
            return atomic;
        }

        const double difference = limit - distance;
        if (difference <= 50.0) {
            const double scaled =
                difference * std::bit_cast<float>(0x3ca3d70au) *
                std::bit_cast<float>(0x437f0000u) + 0.5;
            const auto intensity = static_cast<std::uint8_t>(
                runtime.FloatToLong(scaled));
            const auto color = static_cast<std::uint32_t>(intensity) *
                               0x01010101u;
            static_cast<void>(RwPlugin8450::SetMaterialColor(atomic, color, runtime));
            words.Write(plugin_flags, 0);
        } else if (!words.Read(plugin_flags)) {
            static_cast<void>(RwPlugin8450::SetMaterialColor(atomic, 0xffffffffu, runtime));
            words.Write(plugin_flags, 1);
        }
    }

    const auto callback = PluginData8450(state, words);
    if (callback)
        runtime.InvokeCallback(callback, atomic);
    return atomic;
}

} // namespace pal4::detail
