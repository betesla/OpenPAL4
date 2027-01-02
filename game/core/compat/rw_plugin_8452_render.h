#pragma once

#include "core/compat/rw_plugin_8452.h"
#include <bit>

namespace pal4::detail {
// Keep the compatibility ABI and indexed native adapter on the same
// algorithm. Bind addresses, not values: even the sphere is read only
// after the transform getter and the optional morph resynchronization.
struct Atomic8452Words {
    std::uint32_t atomic;
    IRwPlugin8452Runtime& runtime;
    std::uint32_t Read(std::uint32_t offset) const {
        return runtime.ReadWord(atomic+offset);
    }
    void Write(std::uint32_t offset,std::uint32_t value) const {
        runtime.WriteWord(atomic+offset,value);
    }
};

template<class Runtime,class Words>
std::uint32_t RenderAtomic8452(std::uint32_t atomic,const RwPlugin8452State& state,
                               Runtime& runtime,const Words& words) {
    if (state.geometry_offset < 0) return atomic;
    const auto camera = runtime.ActiveCamera();
    if (camera != 0) {
        const auto transform = runtime.GetObjectTransform(words.Read(4u));
        if ((words.Read(76u) & 2u) != 0)
            runtime.ResyncAtomicSphere(atomic);
        RwPlugin8452Sphere sphere{
            std::bit_cast<float>(words.Read(28u)),
            std::bit_cast<float>(words.Read(32u)),
            std::bit_cast<float>(words.Read(36u)),
            std::bit_cast<float>(words.Read(40u))};
        runtime.CalculateSphere(sphere, transform);
        const auto result = runtime.FrustumTestSphere(camera, sphere);
        words.Write(static_cast<std::uint32_t>(state.geometry_offset) + 4u,
                    static_cast<std::uint32_t>(result));
    }
    // Classification is a side effect, not permission to skip the saved
    // callback. That callback can itself change shared material state.
    const auto callback = words.Read(static_cast<std::uint32_t>(state.geometry_offset));
    runtime.InvokeRender(callback, atomic);
    return atomic;
}
}
