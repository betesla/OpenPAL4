#pragma once
#include <rw.h>
#include <array>
#include "core/effects/render_profile_detail.h"
namespace pal4::graphics {
// librw caches blend factors but has no blend-equation state. Preserve this
// uncached host state at the backend boundary, like the previous effect path.
struct AdditiveEquation {
    GLint rgb{},alpha{};
    AdditiveEquation(){
        portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::blend_equation);
        glGetIntegerv(GL_BLEND_EQUATION_RGB,&rgb);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&alpha);glBlendEquation(GL_FUNC_ADD);
    }
    ~AdditiveEquation(){
        portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::blend_equation);
        glBlendEquationSeparate(rgb,alpha);
    }
};
struct RenderStateScope {
    static constexpr std::array states{rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::CULLMODE,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::GSALPHATEST};
    std::array<rw::uint32,states.size()> values{};
    rw::gl3::Shader* shader=rw::gl3::currentShader;
    bool blend=rw::gl3::getAlphaBlend();
    rw::gl3::TextureStageState textures[2]{};
    RenderStateScope(){
        portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::state);
        for(std::size_t i=0;i<states.size();++i)values[i]=rw::GetRenderState(states[i]);
        for(int i=0;i<2;++i)rw::gl3::getTextureStageState(i,&textures[i]);
    }
    ~RenderStateScope(){
        portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::state);
        for(int i=0;i<2;++i)rw::gl3::setTextureStageState(i,&textures[i]);
        for(std::size_t i=0;i<states.size();++i)rw::SetRenderState(states[i],values[i]);
        rw::gl3::setAlphaBlend(blend);
        // Hidden/empty submissions may never bind a Shader. flushCache also
        // flushes uniforms and requires one; leave cached state dirty until
        // the next actual library draw instead of dereferencing null.
        if(rw::gl3::currentShader)rw::gl3::flushCache();
        if(shader)shader->use();else{rw::gl3::currentShader=nullptr;glUseProgram(0);}
    }
};
}
