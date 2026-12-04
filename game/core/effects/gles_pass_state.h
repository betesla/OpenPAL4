#pragma once
#include <GLES3/gl3.h>

namespace pal4::portable {
// Preserve actual context state across optional scene presentation passes.
// GL drivers such as librw can retain a separate cache of these same values.
struct GlesPassState {
    GLint draw{},read{},program{},vao{},active{},texture[2]{},sampler[2]{},unpack{},viewport[4]{};
    GLboolean mask[4]{},depthMask{};
    const GLenum caps[6]{GL_BLEND,GL_DEPTH_TEST,GL_SCISSOR_TEST,GL_CULL_FACE,GL_STENCIL_TEST,GL_RASTERIZER_DISCARD};
    GLboolean enabled[6]{};
    GlesPassState(){
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
        glGetIntegerv(GL_VIEWPORT,viewport);glGetBooleanv(GL_COLOR_WRITEMASK,mask);glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        for(int i=0;i<2;++i){glActiveTexture(GL_TEXTURE0+i);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture[i]);glGetIntegerv(GL_SAMPLER_BINDING,&sampler[i]);}
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        for(int i=0;i<6;++i){enabled[i]=glIsEnabled(caps[i]);glDisable(caps[i]);}
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_FALSE);
    }
    ~GlesPassState(){
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
        glUseProgram(program);glBindVertexArray(vao);
        for(int i=0;i<2;++i){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,texture[i]);glBindSampler(i,sampler[i]);}
        glActiveTexture(active);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glColorMask(mask[0],mask[1],mask[2],mask[3]);glDepthMask(depthMask);
        for(int i=0;i<6;++i)if(enabled[i])glEnable(caps[i]);
    }
};
}
