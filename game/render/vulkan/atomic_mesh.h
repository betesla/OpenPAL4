#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "core/effects/render_device.h"

namespace rw { struct Atomic; struct Texture; }
namespace pal4::vulkan {
struct AtomicVertex {
    std::array<float,3> position;
    std::array<float,2> uv;
    std::array<float,4> color;
    std::array<float,2> lightUv{};
    std::array<float,4> environmentColor{};
};
struct AtomicBatch {
    std::uint32_t firstIndex{}, indexCount{};
    std::array<float,4> color{};
    // Borrowed from the atomic; valid only while its owner and material live.
    rw::Texture* texture{};
    rw::Texture* lightTexture{};
    float alphaCutoff{-1.f};
    int blend{-1};
    int culling{};
    bool sky{};
    rw::Texture* environmentTexture{};
    bool environment{}, environmentFramebufferAlpha{};
};
struct AtomicMesh {
    std::vector<AtomicVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<AtomicBatch> batches;
    // librw frame LTM in column-major affine form.
    std::array<float,16> objectToWorld{};
};
inline std::array<float,16> ProjectAtomic(const std::array<float,16>& vp,const std::array<float,16>& model){
    std::array<float,16> result{};
    for(unsigned c=0;c<4;++c)for(unsigned r=0;r<4;++r)for(unsigned k=0;k<4;++k)
        result[c*4+r]+=vp[k*4+r]*model[c*4+k];
    return result;
}
#ifdef __SWITCH__
struct SkinWorkStats {
    std::uint64_t frame{}, meshes{}, vertices{}, largestMesh{}, workerMeshes{}, workerVertices{};
    double waitMs{};
};
SkinWorkStats SkinWorkForFrame(std::uint64_t frame);
#endif
// Replaces non-finite UV components only in the upload copy, returning the
// number of submitted vertex components replaced (not unique source vertices).
std::uint64_t PrepareFiniteUvs(AtomicMesh&);
// Copies an actual librw Atomic's non-native mesh; the caller must identify
// skinned pipelines and use their skin-aware path instead of this function.
AtomicMesh CopyStaticAtomic(rw::Atomic&);
// MatFX NOTHING and UVTRANSFORM only; rejects every unsupported authored type.
AtomicMesh CopyUvMatFxAtomic(rw::Atomic&,bool applyMaterialUv,
    const portable::RenderCamera* camera=nullptr,
    const std::array<float,4>* ambient=nullptr);
// Evaluates librw Skin/HAnim transforms on the CPU before Vulkan submission.
AtomicMesh CopySkinnedAtomic(rw::Atomic&);
// Reuses only storage; all current geometry, material, UV and pose data are rebuilt.
void CopySkinnedAtomic(rw::Atomic&,AtomicMesh&);
void CopySkinnedAtomic(rw::Atomic&,AtomicMesh&,const portable::RenderCamera*,const std::array<float,4>*);
using SkinRows = std::vector<std::array<float,4>>;
// Non-empty rows select the vertex shader. Otherwise the mesh is CPU posed.
// The two packed bone index pairs occupy lightUv, not texture coordinates.
void PrepareSkinAtomic(rw::Atomic&,AtomicMesh&,const portable::RenderCamera*,
                       const std::array<float,4>*,SkinRows*);
}
