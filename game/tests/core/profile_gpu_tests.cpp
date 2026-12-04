// Host mock: verifies asynchronous query policy, not driver/GPU correctness.
#include "render/librw/gles_profile_gpu.h"
#include <cstdlib>
#include <iostream>
using namespace pal4::portable::profile;
using pal4::graphics::gles_profile::GpuScope;
namespace {
bool ready{},disjoint{},extension=true;
unsigned queries{},begins{},ends{},reads{};
EGLContext context=reinterpret_cast<EGLContext>(1);
void Gen(GLsizei n,GLuint* names){while(n--)*names++=++queries;}
void Begin(GLenum,GLuint){++begins;}
void End(GLenum){++ends;}
void Get(GLuint,GLenum,GLuint* value){*value=ready;}
void Get64(GLuint,GLenum,std::uint64_t* value){++reads;*value=2000000;}
void Check(bool ok){if(!ok){std::cerr<<"GPU profile policy failed\n";std::exit(1);}}
}
extern "C" EGLContext eglGetCurrentContext(){return context;}
extern "C" const GLubyte* glGetString(GLenum){return reinterpret_cast<const GLubyte*>(extension?"GL_EXT_disjoint_timer_query":"");}
extern "C" void glGetIntegerv(GLenum,GLint* value){*value=disjoint;}
extern "C" __eglMustCastToProperFunctionPointerType eglGetProcAddress(const char* name){
    if(std::strcmp(name,"glGenQueriesEXT")==0)return reinterpret_cast<__eglMustCastToProperFunctionPointerType>(Gen);
    if(std::strcmp(name,"glBeginQueryEXT")==0)return reinterpret_cast<__eglMustCastToProperFunctionPointerType>(Begin);
    if(std::strcmp(name,"glEndQueryEXT")==0)return reinterpret_cast<__eglMustCastToProperFunctionPointerType>(End);
    if(std::strcmp(name,"glGetQueryObjectuivEXT")==0)return reinterpret_cast<__eglMustCastToProperFunctionPointerType>(Get);
    return reinterpret_cast<__eglMustCastToProperFunctionPointerType>(Get64);
}
int main(){
    for(int i=0;i<9;++i){FrameScope frame;GpuScope gpu;}
    Check(queries==8 && begins==8 && ends==8 && reads==0);
    ready=true;{FrameScope frame;GpuScope gpu;}
    Check(reads==8 && begins==9);
    Check(recorder.Request("FRAME 1 0").find("\"gpu_ms\":2")!=std::string::npos);
    disjoint=true;{FrameScope frame;GpuScope gpu;}
    Check(recorder.Request("FRAME 10 0").find("\"gpu_ms\":-1")!=std::string::npos);
    {FrameScope frame;GpuScope gpu(false);}Check(begins==10);
    extension=false;context=reinterpret_cast<EGLContext>(2);
    {FrameScope frame;GpuScope gpu;}
    Check(begins==10);
    recorder.Request("STOP");{FrameScope frame;GpuScope gpu;}Check(begins==10);
    std::cout<<"GPU availability polling, bounded pending queries, disjoint and unsupported paths passed\n";
}
