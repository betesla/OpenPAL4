#pragma once

#include "native_dff_frustum.h"
#include <cstring>

namespace pal4::vulkan {
// Only RW's six plane equations enter DffOutsideFrustum. Keep their original
// single-precision bits (no camera identity, approximate compare or hash).
using DffCameraKey = std::array<std::array<float,4>,6>;

class DffFrustumCache {
public:
    const DffValidatedFrustum& Resolve(const DffCameraKey& key) {
        if(std::memcmp(key_.data(),key.data(),sizeof(key))!=0){
            key_=key;
            std::array<DffFrustumPlane,6> planes;
            for(std::size_t i=0;i<planes.size();++i){
                const auto& p=key[i];
                planes[i]={{p[0],p[1],p[2]},p[3]};
            }
            frustum_=DffValidatedFrustum(planes);
            // Saturate instead of ever reusing an old generation.
            if(generation_!=std::numeric_limits<std::uint64_t>::max())++generation_;
        }
        return frustum_;
    }

    std::uint64_t Generation() const noexcept {
        return frustum_.valid && frustum_.reorderSafe &&
            generation_!=std::numeric_limits<std::uint64_t>::max()?generation_:0;
    }
private:
    DffCameraKey key_{};
    DffValidatedFrustum frustum_{std::array<DffFrustumPlane,6>{}};
    std::uint64_t generation_{};
};

// Owned by the same Atomic as its world box. Invalidate whenever the box
// is rebuilt, including on the uncached / worker verification path.
class DffCullMemo {
public:
    void Invalidate() noexcept {generation_=0;}
    // Called only after the owner verifies the generation, LTM and input hint.
    void Publish(std::uint64_t generation,std::uint8_t hint,bool outside) noexcept {
        generation_=generation;hint_=hint;outside_=outside;
    }
    template<class Axes>
    bool Outside(std::uint64_t generation,const DffWorldBox& box,const Axes& matrix,
                 const DffValidatedFrustum& frustum,std::uint8_t& hint,
                 std::size_t& hits,std::size_t& misses) {
        if(!generation || !box.valid || !box.reorderSafe || !frustum.valid || !frustum.reorderSafe)
            return DffOutsideWithAxes(box,matrix,frustum,&hint);
        if(generation_==generation && hint_==hint){
            ++hits;
            return outside_;
        }
        ++misses;
        const bool outside=DffOutsideWithAxes(box,matrix,frustum,&hint);
        // Repeating the test tries the rejecting plane first; if visible,
        // the test leaves the caller's plane hint unchanged.
        Publish(generation,hint,outside);
        return outside;
    }
private:
    std::uint64_t generation_{};
    std::uint8_t hint_{};
    bool outside_{};
};
}
