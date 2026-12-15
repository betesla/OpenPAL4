#pragma once
#include "core/base/frame_profile.h"
#include <GLES3/gl3.h>
#include <algorithm>
#include <stdexcept>

namespace pal4::sdl_game {
// UI coordinates remain 800x600 while the backing framebuffer may be smaller.
class FramePresenter {
public:
    static constexpr int width=800, height=600;
    explicit FramePresenter(int render_width=width,int render_height=height)
        :render_width_(render_width),render_height_(render_height) {
        if(render_width_<=0 || render_height_<=0)throw std::invalid_argument("invalid render dimensions");
        glGenFramebuffers(1,&framebuffer_);
        glBindFramebuffer(GL_FRAMEBUFFER,framebuffer_);
        glGenRenderbuffers(1,&color_);
        glBindRenderbuffer(GL_RENDERBUFFER,color_);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA8,render_width_,render_height_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,color_);
        glGenRenderbuffers(1,&depth_);
        glBindRenderbuffer(GL_RENDERBUFFER,depth_);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,render_width_,render_height_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth_);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
            Release();
            throw std::runtime_error("4:3 framebuffer initialization failed");
        }
    }
    ~FramePresenter(){Release();}
    FramePresenter(const FramePresenter&)=delete;
    FramePresenter& operator=(const FramePresenter&)=delete;
    int RenderWidth() const {return render_width_;}
    int RenderHeight() const {return render_height_;}
    void Bind() const {
        glBindFramebuffer(GL_FRAMEBUFFER,framebuffer_);
        glViewport(0,0,render_width_,render_height_);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    }
    void Present(int output_width,int output_height) const {
        pal4::portable::profile::Scope timing("present.blit");
        if(output_width<=0 || output_height<=0)return;
        // Integer multiples of 4:3 keep the destination ratio exact.
        const int unit=std::min(output_width/4,output_height/3);
        const int w=unit*4,h=unit*3;
        const int x=(output_width-w)/2,y=(output_height-h)/2;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_RASTERIZER_DISCARD);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(0,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,framebuffer_);
        glBlitFramebuffer(0,0,render_width_,render_height_,x,y,x+w,y+h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glViewport(0,0,output_width,output_height);
    }
private:
    int render_width_,render_height_;
    GLuint framebuffer_{},color_{},depth_{};
    void Release() {
        if(depth_)glDeleteRenderbuffers(1,&depth_);
        if(color_)glDeleteRenderbuffers(1,&color_);
        if(framebuffer_)glDeleteFramebuffers(1,&framebuffer_);
    }
};
}
