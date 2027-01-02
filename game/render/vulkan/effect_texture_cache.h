#pragma once
#include "../../core/base/performance_policy.h"
#include "../../core/scene/scene.h"
#include <array>
#include <memory>

namespace pal4::vulkan {
// Effect instances can have independent lifetimes and identical textures.
// A slot is only a hint. Never rely on the image name, pointer or a hash
// alone to decide whether the existing read-only sampler may be shared.
template<class Owner>
class EffectTextureCache {
    struct Entry {
        portable::Texture image;
        std::shared_ptr<Owner> owner;
    };
    static constexpr const auto& limits=performance::policy;
    static_assert(!limits.reuseEffects || limits.effectTextureSlots>0);
    std::array<std::weak_ptr<Entry>,limits.reuseEffects?limits.effectTextureSlots:1> slots_{};
public:
    template<class Build>
    std::shared_ptr<Owner> Acquire(const portable::Texture& image,Build build) {
        const auto size=image.rgba.size();
        if(!limits.reuseEffects || !size || size>limits.effectTextureMaxBytes)return build();
        std::size_t key=image.width*31u+image.height;
        for(unsigned i=1;i<=32;++i)key=key*131u+image.rgba[(size-1)*i/32];
        auto& slot=slots_[key%slots_.size()];
        if(auto hit=slot.lock()) {
            const auto& old=hit->image;
            if(old.width==image.width && old.height==image.height && old.filter==image.filter &&
               old.address==image.address && old.rgba==image.rgba)
                return std::shared_ptr<Owner>(hit,hit->owner.get());
        }
        auto entry=std::make_shared<Entry>();
        entry->owner=build();
        entry->image=image;
        entry->image.blocks.reset();
        slot=entry;
        return std::shared_ptr<Owner>(entry,entry->owner.get());
    }
};
} // namespace pal4::vulkan
