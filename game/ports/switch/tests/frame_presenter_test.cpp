// Offscreen GLES3 test; links only EGL/GLESv2, no game assets or visible window.
#include "../../../app/sdl/frame_presenter.h"
#include <EGL/egl.h>
#include <array>
#include <cstdio>
#include <vector>

namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Context {
    EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLSurface surface=EGL_NO_SURFACE;
    EGLContext context=EGL_NO_CONTEXT;
    Context(int width,int height){
        Check(eglInitialize(display,nullptr,nullptr),"eglInitialize");
        const EGLint attributes[]{EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_SAMPLES,0,EGL_NONE};
        EGLConfig config{};EGLint count{};
        Check(eglChooseConfig(display,attributes,&config,1,&count)&&count==1,"eglChooseConfig");
        const EGLint dimensions[]{EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};
        const EGLint version[]{EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        surface=eglCreatePbufferSurface(display,config,dimensions);
        context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        Check(eglMakeCurrent(display,surface,surface,context),"eglMakeCurrent");
    }
    ~Context(){
        eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        eglDestroyContext(display,context);eglDestroySurface(display,surface);eglTerminate(display);
    }
};
void Run(int width,int height,int render_width=800,int render_height=600){
    Context context(width,height);
    pal4::sdl_game::FramePresenter frame(render_width,render_height);
    frame.Bind();
    const std::array<std::array<unsigned char,4>,4> colors{{{255,0,0,255},{0,255,0,255},{0,0,255,255},{255,255,255,255}}};
    glEnable(GL_SCISSOR_TEST);
    for(int i=0;i<4;++i){
        glScissor((i%2)*(render_width/2),(i/2)*(render_height/2),render_width/2,render_height/2);
        const auto& c=colors[i];glClearColor(c[0]/255.f,c[1]/255.f,c[2]/255.f,1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    // Deliberately leave hostile UI state; presentation must clear all bars.
    glScissor(0,0,1,1);glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    frame.Present(width,height);
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width)*height*4);
    glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    Check(glGetError()==GL_NO_ERROR,"GL error");
    const int unit=std::min(width/4,height/3),w=unit*4,h=unit*3,x0=(width-w)/2,y0=(height-h)/2;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const auto* p=&pixels[(static_cast<std::size_t>(y)*width+x)*4];
        const bool inside=x>=x0 && x<x0+w && y>=y0 && y<y0+h;
        if(!inside){Check(p[0]==0&&p[1]==0&&p[2]==0&&p[3]==255,"non-black letterbox pixel");continue;}
        // Ignore the two-pixel interpolation band at quadrant boundaries.
        if(std::abs(x-(x0+w/2))<=2 || std::abs(y-(y0+h/2))<=2)continue;
        const auto& expected=colors[(y>=y0+h/2?2:0)+(x>=x0+w/2?1:0)];
        for(int c=0;c<4;++c)Check(p[c]==expected[c],"scaled image changed color/orientation");
    }
    frame.Bind();GLint viewport[4]{};glGetIntegerv(GL_VIEWPORT,viewport);
    Check(viewport[0]==0&&viewport[1]==0&&viewport[2]==render_width&&viewport[3]==render_height,"next-frame canvas not restored");
    std::printf("PASS %dx%d -> %dx%d at %d,%d; render %dx%d checked\n",width,height,w,h,x0,y0,render_width,render_height);
}
}
int main(){try{Run(1280,720);Run(1920,1080);Run(800,600);Run(640,480);Run(600,800);Run(640,480,640,480);return 0;}
catch(const std::exception& error){std::fprintf(stderr,"FAIL %s\n",error.what());return 1;}}
