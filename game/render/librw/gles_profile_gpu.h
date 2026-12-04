#pragma once
#include "core/base/frame_profile.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cstring>

namespace pal4::graphics::gles_profile {
using portable::profile::active;
using portable::profile::current;
using portable::profile::recorder;
// EXT timer queries are read only when available. Never glFinish or wait for GPU.
class GpuTimer {
    using Gen=void(*)(GLsizei,GLuint*);using Begin=void(*)(GLenum,GLuint);
    using End=void(*)(GLenum);using Get=void(*)(GLuint,GLenum,GLuint*);
    using Get64=void(*)(GLuint,GLenum,std::uint64_t*);
    struct Slot {GLuint query{};std::uint64_t frame{};bool pending{};};
    EGLContext context_{EGL_NO_CONTEXT};Gen gen_{};Begin begin_{};End end_{};Get get_{};Get64 get64_{};
    std::array<Slot,8> slots_{};int active_{-1};
public:
    void BeginFrame(){
        if(!active)return;
        const auto context=eglGetCurrentContext();
        if(context!=context_){
            context_=context;slots_={};active_=-1;gen_=nullptr;
            const auto* ext=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
            if(!ext || !std::strstr(ext,"GL_EXT_disjoint_timer_query"))return;
            gen_=reinterpret_cast<Gen>(eglGetProcAddress("glGenQueriesEXT"));
            begin_=reinterpret_cast<Begin>(eglGetProcAddress("glBeginQueryEXT"));
            end_=reinterpret_cast<End>(eglGetProcAddress("glEndQueryEXT"));
            get_=reinterpret_cast<Get>(eglGetProcAddress("glGetQueryObjectuivEXT"));
            get64_=reinterpret_cast<Get64>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
            if(!gen_ || !begin_ || !end_ || !get_ || !get64_){gen_=nullptr;return;}
            for(auto& s:slots_)gen_(1,&s.query);
        }
        if(!gen_)return;
        GLint disjoint=0;glGetIntegerv(0x8FBB,&disjoint);
        for(auto& s:slots_)if(s.pending){
            GLuint ready=0;get_(s.query,0x8867,&ready);
            if(ready){std::uint64_t ns=0;get64_(s.query,0x8866,&ns);recorder.Gpu(s.frame,disjoint?-1:double(ns)/1000000);s.pending=false;}
            else if(disjoint)s.pending=false;
        }
        current.gpu_state=4;
        for(unsigned i=0;i<slots_.size();++i)if(!slots_[i].pending){active_=static_cast<int>(i);slots_[i].frame=current.id;current.gpu_state=1;begin_(0x88BF,slots_[i].query);return;}
    }
    void EndFrame(){if(active_>=0){end_(0x88BF);slots_[active_].pending=true;active_=-1;}}
};
inline thread_local GpuTimer gpu_timer;
class GpuScope {public:explicit GpuScope(bool begin=true){if(begin)gpu_timer.BeginFrame();}~GpuScope(){gpu_timer.EndFrame();}GpuScope(const GpuScope&)=delete;GpuScope& operator=(const GpuScope&)=delete;};
}
