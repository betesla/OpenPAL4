#pragma once

#include "core/effects/effect_billboard.h"
#include "core/effects/effect_particle.h"
#include "core/effects/effect_renderer.h"
#include "core/effects/particle_camera_axes.h"
#include "core/effects/effect_transform.h"
#include <stdexcept>
#include <utility>

namespace pal4::portable {

// Both standalone effects and equipment hooks can select a PTank or a
// collection of oriented GeoPlanes. The latter share a single mesh, but
// have independent transforms, material colors and culling.
inline Scene CreateParticleDrawMesh(const EffectParticle& particle) {
    return particle.IsCollection() ? particle.CollectionTemplate().Mesh()
                                   : CreateParticleScene(particle);
}

inline EffectRenderState ParticleDrawState(const EffectParticle& particle,EffectParticleLook look){
    const auto dst=particle.DestinationBlend();
    if(particle.SourceBlend()!=5 || (dst!=2 && dst!=6))
        throw std::logic_error("effect particle blend is not bound");
    EffectRenderState state;
    state.destination=dst==2 ? EffectBlendFactor::one : EffectBlendFactor::inverse_source_alpha;
    state.particle_look=look;
    return state;
}

// Preserve translucent ordering: merge only contiguous GeoPlanes with the
// same winding, using the layout produced by GeoPlaneObject::MeshData.
template<class Submit>
bool PrepareParticleInstances(const Scene& mesh,const EffectParticle& particle,
                              const std::array<float,16>& axes,EffectParticleLook look,Submit&& submit){
    if(!particle.Visible())return true;
    auto state=ParticleDrawState(particle,look);
    if(!particle.IsCollection()){
        auto sprites=BuildParticleInstances(particle,axes);
        if(!sprites.empty())submit(std::move(sprites),state);
        return true;
    }
    const auto& v=mesh.vertices;
    if(mesh.draws.size()!=1 || mesh.draws.front().count!=6 || v.size()!=6 ||
       v[0].position[0]!=v[1].position[0] || v[0].position[1]!=v[2].position[1] ||
       v[0].uv0[0]!=v[1].uv0[0] || v[0].uv0[1]!=v[2].uv0[1])return false;
    const float w=(v[2].position[0]-v[0].position[0])*.5f;
    const float h=(v[0].position[1]-v[1].position[1])*.5f;
    const float x=v[0].position[0]+w,y=v[1].position[1]+h;
    const auto visuals=particle.CollectionVisuals();
    std::vector<ParticleInstance> run;
    run.reserve(visuals.size());
    for(const auto* visual:visuals){
        const auto color=visual->CollectionColor();
        if(!color[3])continue;
        const auto cull=visual->RenderState().cull;
        if(!run.empty() && cull!=state.cull){
            submit(std::move(run),state);
            run.clear();
        }
        state.cull=cull;
        const auto& m=visual->Transform();
        ParticleInstance q{};
        for(unsigned i=0;i<3;++i){
            q.center[i]=m[12+i]+x*m[i]+y*m[4+i];
            q.halfRight[i]=w*m[i];
            q.halfUp[i]=h*m[4+i];
        }
        q.uv={v[0].uv0[0],v[0].uv0[1],v[2].uv0[0],v[1].uv0[1]};
        q.color=color;
        run.push_back(q);
    }
    if(!run.empty())submit(std::move(run),state);
    return true;
}

template<class Submit>
void PrepareParticleDraws(Scene& mesh, const EffectParticle& particle,
                          const std::array<float,16>& axes, EffectParticleLook look,
                          Submit&& submit) {
    if (!particle.Visible()) return;
    auto state=ParticleDrawState(particle,look);
    if (!particle.IsCollection()) {
        UpdateParticleScene(mesh, particle, axes);
        submit(IdentityEffectMatrix(), state, std::span<const DrawAppearance>{});
        return;
    }
    for (const auto* visual : particle.CollectionVisuals()) {
        const auto color = visual->CollectionColor();
        if (!color[3]) continue;
        std::array<float,4> rgba{};
        for (unsigned c = 0; c < 4; ++c) rgba[c] = float(color[c]) / 255.f;
        const DrawAppearance appearance{true,rgba};
        state.cull = visual->RenderState().cull;
        submit(visual->Transform(), state, std::span{&appearance,1});
    }
}

inline std::uint32_t DrawAttachedParticles(EffectRenderer& renderer, Scene& mesh,
                                           const EffectParticle& particle, const RenderCamera& camera) {
    if(!particle.Visible())return 0;
    std::uint32_t triangles{};
    if(renderer.SupportsParticleInstances() &&
       PrepareParticleInstances(mesh,particle,ParticleCameraAxes(camera),{},
           [&](auto&& sprites,const auto& state){triangles+=renderer.RenderParticles(sprites,state);}))
        return triangles;
    PrepareParticleDraws(mesh, particle, ParticleCameraAxes(camera), {},
        [&](const auto& transform, const auto& state, auto appearance) {
            if (!mesh.draws.empty() && mesh.draws.front().count)
                triangles += renderer.Render(mesh.vertices, mesh.draws, transform, state, appearance);
        });
    return triangles;
}

}  // namespace pal4::portable
