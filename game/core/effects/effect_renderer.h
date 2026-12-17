#pragma once
#include "core/scene/scene.h"
#include "core/effects/effect_render_state.h"
#include "core/effects/particle_instance.h"
#include <span>
#include <stdexcept>
namespace pal4::portable {
// Consumes evaluated effect geometry and material state. No simulation, random
// samples, billboard construction or game clocks belong to the GPU backend.
class EffectRenderer {
public:
    virtual ~EffectRenderer()=default;
    // Transactional texture replacement; dynamic vertices are supplied at draw.
    virtual void Build(std::span<const Texture>)=0;
    virtual bool SupportsParticleInstances() const noexcept {return false;}
    virtual std::uint32_t RenderParticles(std::span<const ParticleInstance>,const EffectRenderState&){
        throw std::logic_error("particle instancing unavailable");
    }
    // Prelight represents original RGBA8 divided by 255. Material tint remains
    // floating point. Unsupported lightmapped Im3D input is rejected explicitly.
    virtual std::uint32_t Render(std::span<const Vertex>,std::span<const Draw>,
                                const std::array<float,16>& model,const EffectRenderState&,
                                std::span<const DrawAppearance> appearance={})=0;
};
}
