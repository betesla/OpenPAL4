#include "render/librw/librw_oldtv_pass.h"
#include <rw.h>
#include <stdexcept>
#include <string>

namespace pal4::graphics {
namespace {
GLuint Compile(GLenum type, const std::string& source) {
    const GLuint shader=glCreateShader(type);
    if(!shader)throw std::runtime_error("OldTV glCreateShader failed");
    const char* text=source.c_str();glShaderSource(shader,1,&text,nullptr);glCompileShader(shader);
    GLint ok{};glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){GLint length{};glGetShaderiv(shader,GL_INFO_LOG_LENGTH,&length);
        std::string log(static_cast<std::size_t>(length>0?length:1),'\0');glGetShaderInfoLog(shader,length,nullptr,log.data());
        glDeleteShader(shader);throw std::runtime_error("OldTV shader compilation failed: "+log);}
    return shader;
}
void Restore(GLenum cap, GLboolean enabled){if(enabled)glEnable(cap);else glDisable(cap);}
}
void LibrwOldTvPass::Initialize() {
    if(program_ || vao_)throw std::logic_error("OldTV already initialized");
    const auto* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if(!version)throw std::logic_error("OldTV requires a current context");
    const std::string header=std::string(version).find("OpenGL ES")!=std::string::npos
        ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n";
    const auto vs=Compile(GL_VERTEX_SHADER,header+R"(
        out vec2 uv;
        void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=p;gl_Position=vec4(p*2.0-1.0,0.0,1.0);})");
    GLuint fs{};
    try {
        // Original ps_1_1 bytecode folds the multiplier into c1=(1.35,
        // 0.75,0.375,1); its constant register clamps the red component.
        fs=Compile(GL_FRAGMENT_SHADER,header+R"(
            uniform sampler2D sourceImage;in vec2 uv;out vec4 pixel;
            void main(){float y=dot(texture(sourceImage,uv).rgb,vec3(0.45,0.65,0.25));
                pixel=vec4(y*clamp(vec3(1.35,0.75,0.375),-1.0,1.0),1.0);})");
        program_=glCreateProgram();if(!program_)throw std::runtime_error("OldTV glCreateProgram failed");
        glAttachShader(program_,vs);glAttachShader(program_,fs);glLinkProgram(program_);
        GLint ok{};glGetProgramiv(program_,GL_LINK_STATUS,&ok);
        if(!ok){GLint length{};glGetProgramiv(program_,GL_INFO_LOG_LENGTH,&length);
            std::string log(static_cast<std::size_t>(length>0?length:1),'\0');glGetProgramInfoLog(program_,length,nullptr,log.data());
            throw std::runtime_error("OldTV program link failed: "+log);}
        source_=glGetUniformLocation(program_,"sourceImage");glGenVertexArrays(1,&vao_);
        if(!vao_ || source_<0)throw std::runtime_error("OldTV initialization failed");
    }catch(...){glDeleteShader(vs);if(fs)glDeleteShader(fs);Release();throw;}
    glDeleteShader(vs);glDeleteShader(fs);
}
void LibrwOldTvPass::Draw(std::uint32_t texture) {
    if(!program_ || !vao_ || !texture)throw std::logic_error("OldTV requires initialized program and source texture");
    GLint program{},vao{},active{},binding{},sampler{};GLboolean depthMask{},colorMask[4]{};
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);glGetIntegerv(GL_SAMPLER_BINDING,&sampler);
    glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);glGetBooleanv(GL_COLOR_WRITEMASK,colorMask);
    const auto blend=glIsEnabled(GL_BLEND),depth=glIsEnabled(GL_DEPTH_TEST),scissor=glIsEnabled(GL_SCISSOR_TEST),cull=glIsEnabled(GL_CULL_FACE),stencil=glIsEnabled(GL_STENCIL_TEST);
    glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_FALSE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glBindTexture(GL_TEXTURE_2D,texture);glBindSampler(0,0);glUseProgram(program_);glUniform1i(source_,0);glBindVertexArray(vao_);glDrawArrays(GL_TRIANGLES,0,3);
    glBindVertexArray(vao);glUseProgram(program);glBindTexture(GL_TEXTURE_2D,binding);glBindSampler(0,sampler);glActiveTexture(active);
    glDepthMask(depthMask);glColorMask(colorMask[0],colorMask[1],colorMask[2],colorMask[3]);
    Restore(GL_BLEND,blend);Restore(GL_DEPTH_TEST,depth);Restore(GL_SCISSOR_TEST,scissor);Restore(GL_CULL_FACE,cull);Restore(GL_STENCIL_TEST,stencil);
}
void LibrwOldTvPass::Release(){if(program_)glDeleteProgram(program_);if(vao_)glDeleteVertexArrays(1,&vao_);Abandon();}
void LibrwOldTvPass::Abandon() noexcept {program_=vao_=0;source_=0;}
}
