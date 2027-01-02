#pragma once
#include "atomic_mesh.h"
#ifdef __SWITCH__
#include "rigid_effect_bounds.h"
#endif
#include <span>

namespace pal4::vulkan {
// Only the native actor owner can guarantee immutable bind vertices, BinMesh
// indices and weights. A temporary material, pose or texture is not a key.
struct NativeSkinTemplate {
    AtomicMesh mesh;
    std::uint64_t repairedUvs{};
#ifdef __SWITCH__
    RigidEffectBounds effectBounds;
#endif
    std::uint64_t bindIdentity{};
};

class ScopedNativeSkin {
    inline static thread_local const ScopedNativeSkin* active_{};
    const ScopedNativeSkin* previous_;
public:
    rw::Atomic& atomic;
    NativeSkinTemplate& storage;
    std::span<const std::uint8_t> bones;
    std::span<const std::array<float,4>> prepared;
    ScopedNativeSkin(rw::Atomic& a,NativeSkinTemplate& cache,std::span<const std::uint8_t> order)
        :previous_(active_),atomic(a),storage(cache),bones(order){active_=this;}
    ~ScopedNativeSkin(){active_=previous_;}
    ScopedNativeSkin(const ScopedNativeSkin&)=delete;
    ScopedNativeSkin& operator=(const ScopedNativeSkin&)=delete;
    static const ScopedNativeSkin* Current(rw::Atomic& atomic) noexcept {
        return active_ && &active_->atomic==&atomic ? active_ : nullptr;
    }
};

// On a miss the normal skin decoder remains authoritative.
bool PrepareNativeSkin(const ScopedNativeSkin&,SkinRows&);
#ifdef __SWITCH__
bool RigidEffectOutside(const ScopedNativeSkin&,const std::array<float,16>& vp,
                        std::uint32_t width,std::uint32_t height);
#endif
}
