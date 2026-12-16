#pragma once

#include "core/effects/effect_billboard.h"
#include "core/effects/effect_particle.h"
#include "core/effects/effect_renderer.h"
#include "core/effects/particle_camera_axes.h"
#include "core/effects/effect_transform.h"
#include <stdexcept>

namespace pal4::portable {

// Both standalone effects and equipment hooks can select a PTank or a
// collection of oriented GeoPlanes. The latter share a single mesh, but
// have independent transforms, material colors and culling.
inline Scene CreateParticleDrawMesh(const EffectParticle& particle) {
    return particle.IsCollection() ? particle.CollectionTemplate().Mesh()
                                   : CreateParticleScene(particle);
}

template<class Submit>
void PrepareParticleDraws(Scene& mesh, const EffectParticle& particle,
                          const std::array<float,16>& axes, EffectParticleLook look,
                          Submit&& submit) {
    if (!particle.Visible()) return;
    const auto dst = particle.DestinationBlend();
    if (particle.SourceBlend() != 5 || (dst != 2 && dst != 6))
        throw std::logic_error("effect particle blend is not bound");
    EffectRenderState state;
    state.destination = dst == 2 ? EffectBlendFactor::one : EffectBlendFactor::inverse_source_alpha;
    state.particle_look = look;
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
    std::uint32_t triangles{};
    PrepareParticleDraws(mesh, particle, ParticleCameraAxes(camera), {},
        [&](const auto& transform, const auto& state, auto appearance) {
            if (!mesh.draws.empty() && mesh.draws.front().count)
                triangles += renderer.Render(mesh.vertices, mesh.draws, transform, state, appearance);
        });
    return triangles;
}

}  // namespace pal4::portable
