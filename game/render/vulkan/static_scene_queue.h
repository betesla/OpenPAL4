#pragma once

#include "core/effects/scene_render_queue.h"
#include "core/scene/scene_renderer.h"

#include <cstring>
#include <memory>
#include <vector>

namespace pal4::vulkan {
// Only for visible, deferred environment meshes. The queue owns the sort
// distance. Snapshot the evaluated tint, not the borrowed callback result.
struct NativeDffItem {
    std::size_t atomic,mesh;
    std::uint64_t foliagePass;
    std::array<float,4> color;
    float cutoff;
    portable::SceneCulling culling;
    std::optional<bool> modulate;
    bool serialCache;

    static bool CanPack(const portable::DrawAppearance& a) noexcept {
        // Even a -0 in an otherwise identity matrix must survive the slow
        // path if an earlier callback changes geometry before execution.
        using namespace portable;
        return !a.preserve_native_uv &&
            std::memcmp(a.uv[0].data(),kIdentityUv.data(),sizeof(float)*kIdentityUv.size())==0 &&
            std::memcmp(a.uv[1].data(),kIdentityUv.data(),sizeof(float)*kIdentityUv.size())==0;
    }
    portable::DrawAppearance Appearance() const {
        portable::DrawAppearance a{true,color};
        a.modulate_material=modulate;
        return a;
    }
};

struct BspQueueItem {
    std::size_t index;
    portable::DrawAppearance appearance;
    float cutoff;
    portable::SceneCulling culling;
};

// One owner per traversal, not a mutable scratch area on the renderer. Queues
// may outlive a rebuild and two submissions may overlap before either flushes.
template<class Resources,class Item,void (*Render)(Resources&,const Item&)>
struct StaticSceneQueue {
    std::shared_ptr<Resources> resources;
    std::vector<Item> items;

    void Draw(std::size_t slot) const {Render(*resources,items[slot]);}
    static void Append(std::shared_ptr<StaticSceneQueue>& snapshot,
                       const std::shared_ptr<Resources>& resources,std::size_t reserve,
                       portable::SceneRenderQueue& queue,portable::SceneRenderQueue::RunScope scope,
                       float distance,const Item& item){
        if(!snapshot){
            snapshot=std::make_shared<StaticSceneQueue>();
            snapshot->resources=resources;
            snapshot->items.reserve(reserve);
        }
        const auto slot=snapshot->items.size();
        snapshot->items.push_back(item);
        queue.EnqueueIndexed(distance,snapshot,slot,scope);
    }
};
}
