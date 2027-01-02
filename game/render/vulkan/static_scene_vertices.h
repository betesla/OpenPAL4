#pragma once
#include "atomic_mesh.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <type_traits>

namespace pal4::vulkan {
// BSP expands corners for UV repair. DFFs can split the same vertex across
// cards, faces or materials. In the immutable upload only, after UV repair,
// keep each referenced bit pattern once, including signed zero.
inline void CompactStaticSceneVertices(AtomicMesh& mesh) {
    static_assert(std::is_trivially_copyable_v<AtomicVertex> && sizeof(AtomicVertex)==15*sizeof(std::uint32_t));
    using Slot=std::uint16_t;
    constexpr auto empty=std::numeric_limits<Slot>::max();
    auto& vertices=mesh.vertices;
    const auto count=vertices.size();
    if(count<4 || count>empty || mesh.indices.empty())return;
    // CopyStaticAtomic validates the indices. Keep the helper safe for
    // independently constructed meshes too, before touching either array.
    if(*std::max_element(mesh.indices.begin(),mesh.indices.end())>=count)return;

    std::size_t unique=0;
    {
        // One short-lived table per batch, not one allocation per vertex.
        // At the 65,535-corner BSP limit this needs less than 384 KiB.
        const auto capacity=std::bit_ceil(2*count);
        std::vector<Slot> scratch(capacity+count,empty);
        auto* remap=scratch.data()+capacity;
        for(auto index:mesh.indices)remap[index]=0;
        for(std::size_t i=0;i<count;++i){
            if(remap[i]==empty)continue;
            const auto& vertex=vertices[i];
            std::uint32_t hash=2166136261u;
            for(auto word:std::bit_cast<std::array<std::uint32_t,15>>(vertex))
                hash=(hash^word)*16777619u;
            std::size_t slot=(hash^(hash>>16))&(capacity-1);
            while(scratch[slot]!=empty && std::memcmp(&vertices[scratch[slot]],&vertex,sizeof(vertex))!=0)
                slot=(slot+1)&(capacity-1);
            if(scratch[slot]==empty){
                scratch[slot]=static_cast<Slot>(unique);
                if(unique!=i)vertices[unique]=vertex;
                ++unique;
            }
            remap[i]=scratch[slot];
        }
        if(unique==count)return;
        // Never reorder primitives, remove degenerate triangles or change
        // batch ranges. In particular, opposite-winding faces must survive.
        for(auto& index:mesh.indices)index=remap[index];
    }
    vertices.resize(unique);
    vertices.shrink_to_fit();
}
}
