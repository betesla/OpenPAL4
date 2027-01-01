#include "movie_player.h"
#include "movie_stream.h"
#include <SDL.h>
#include <mpv/render.h>
#ifndef PAL4_SDL_VULKAN
#include <GLES3/gl3.h>
#include <mpv/render_gl.h>
#endif
#include <ostream>
#include <stdexcept>
namespace pal4::sdl_game {
namespace {
std::uint64_t Ticks(){const auto value=SDL_GetPerformanceCounter(),frequency=SDL_GetPerformanceFrequency();return value/frequency*1000+(value%frequency)*1000/frequency;}
void Check(int code,const char* operation){if(code<0)throw std::runtime_error(std::string(operation)+": "+mpv_error_string(code));}
#ifndef PAL4_SDL_VULKAN
void* Proc(void*,const char* name){return SDL_GL_GetProcAddress(name);}
// libmpv requires standard GL state on entry, including sampler objects left
// by scene/CEGUI rendering. Its video textures must not inherit scene samplers.
void PrepareVideoGl(){
    glUseProgram(0);glBindVertexArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
    glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);glDisable(GL_RASTERIZER_DISCARD);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);
    GLint units{};glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&units);
    for(GLint unit=0;unit<units;++unit)glBindSampler(unit,0);
    glActiveTexture(GL_TEXTURE0);
}
#endif
}
class MpvMoviePlayer final : public MoviePlayer {
public:
    std::unique_ptr<MovieStream> source;std::uint64_t started_ms=Ticks();
    mpv_handle* mpv{};mpv_render_context* render{};int error{};
    explicit MpvMoviePlayer(std::unique_ptr<MovieStream> stream,std::string_view audio_backend)
        :MpvMoviePlayer(std::move(stream),audio_backend,{}){}
    MpvMoviePlayer(std::unique_ptr<MovieStream> stream,std::string_view audio_backend,
                   std::string_view mounted_format):source(std::move(stream)){
        mpv=mpv_create();if(!mpv)throw std::runtime_error("mpv allocation failed");
        try{Check(mpv_set_option_string(mpv,"config","no"),"mpv config");Check(mpv_set_option_string(mpv,"terminal","no"),"mpv terminal");if(!audio_backend.empty())Check(mpv_set_option_string(mpv,"ao",std::string(audio_backend).c_str()),"mpv audio");Check(mpv_set_option_string(mpv,"vo","libmpv"),"mpv video");Check(mpv_set_option_string(mpv,"hwdec","no"),"mpv software decoding");Check(mpv_request_log_messages(mpv,"info"),"mpv log subscription");
            if(!mounted_format.empty()){
                // The VK renderer consumes CPU-side RGBA. Prefer a copy-back
                // hardware decoder only for mounted MP4; libmpv can still use
                // software if no compatible HW profile/device is available.
                if(mounted_format=="mov"){
                    (void)mpv_set_option_string(mpv,"hwdec","auto-copy");
                    (void)mpv_set_option_string(mpv,"video-sync","audio");
                }
                // A signed media member grants no authority to follow references
                // or let a playlist select another URL. Keep the custom stream.
                Check(mpv_set_option_string(mpv,"access-references","no"),"mounted movie references");
                Check(mpv_set_option_string(mpv,"demuxer","lavf"),"mounted movie demuxer");
                Check(mpv_set_option_string(mpv,"demuxer-lavf-format",mounted_format=="mov"?"mov":"bink"),
                      "mounted movie format");
            }
            const int gamepad_option=mpv_set_option_string(mpv,"input-gamepad","no");
            if(gamepad_option!=MPV_ERROR_OPTION_NOT_FOUND)Check(gamepad_option,"mpv gamepad");
            Check(mpv_initialize(mpv),"mpv initialize");if(source)source->Bind(mpv);
#ifdef PAL4_SDL_VULKAN
            {const char* api=MPV_RENDER_API_TYPE_SW;mpv_render_param params[]={{MPV_RENDER_PARAM_API_TYPE,const_cast<char*>(api)},{MPV_RENDER_PARAM_INVALID,nullptr}};Check(mpv_render_context_create(&render,mpv,params),"mpv software context");}
#else
            {PrepareVideoGl();mpv_opengl_init_params gl{Proc,nullptr};const char* api=MPV_RENDER_API_TYPE_OPENGL;mpv_render_param params[]={{MPV_RENDER_PARAM_API_TYPE,const_cast<char*>(api)},{MPV_RENDER_PARAM_OPENGL_INIT_PARAMS,&gl},{MPV_RENDER_PARAM_INVALID,nullptr}};Check(mpv_render_context_create(&render,mpv,params),"mpv GLES context");}
#endif
        }catch(...){if(render)mpv_render_context_free(render);mpv_terminate_destroy(mpv);throw;}
    }
    ~MpvMoviePlayer(){if(render)mpv_render_context_free(render);if(mpv)mpv_terminate_destroy(mpv);}
    void Load(const std::string& path){Check(mpv_set_property_string(mpv,"loop-file","no"),"media loop");const char* command[]={"loadfile",path.c_str(),nullptr};Check(mpv_command(mpv,command),"media load");}
    void Pause(bool paused) override{int flag=paused?1:0;Check(mpv_set_property(mpv,"pause",MPV_FORMAT_FLAG,&flag),"media pause");}
    void SetSpeed(double speed) override{Check(mpv_set_property(mpv,"speed",MPV_FORMAT_DOUBLE,&speed),"movie playback speed");}
    std::string Error() const override{return error?mpv_error_string(error):"";}
    void Poll(std::ostream& trace) override{for(unsigned i=0;i<64;++i){const auto* event=mpv_wait_event(mpv,0);if(event->event_id==MPV_EVENT_NONE)break;if(event->event_id==MPV_EVENT_LOG_MESSAGE){const auto* log=static_cast<mpv_event_log_message*>(event->data);trace<<"mpv ["<<log->prefix<<"] "<<log->text<<std::flush;}if(event->event_id==MPV_EVENT_FILE_LOADED){loaded=true;trace<<"movie ready ms="<<Ticks()-started_ms<<std::endl;}if(event->event_id==MPV_EVENT_END_FILE){const auto* end=static_cast<mpv_event_end_file*>(event->data);ended=true;error=end->reason==MPV_END_FILE_REASON_EOF?0:end->error?end->error:MPV_ERROR_GENERIC;}}
        if(loaded&&!ended)(void)mpv_get_property(mpv,"time-pos",MPV_FORMAT_DOUBLE,&position);

    }
    void Draw(int width,int height,const MovieFrameSink& sink) override {
#ifdef PAL4_SDL_VULKAN

    if(!render)return;
    if(!sink||width<=0||height<=0)throw std::logic_error("Vulkan movie frame sink is unavailable");
    std::vector<std::uint8_t> pixels(std::size_t(width)*height*4);int size[]={width,height};std::size_t stride=std::size_t(width)*4;
    char format[]="rgb0";mpv_render_param params[]={{MPV_RENDER_PARAM_SW_SIZE,size},{MPV_RENDER_PARAM_SW_FORMAT,format},
        {MPV_RENDER_PARAM_SW_STRIDE,&stride},{MPV_RENDER_PARAM_SW_POINTER,pixels.data()},{MPV_RENDER_PARAM_INVALID,nullptr}};
    (void)mpv_render_context_update(render);Check(mpv_render_context_render(render,params),"mpv software render");
    for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=255;sink(pixels,width,height);mpv_render_context_report_swap(render);++frames;

#else

    if(!render)return;
    GLint target=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&target);mpv_opengl_fbo fbo{target,width,height,0};int flip=1;mpv_render_param params[]={{MPV_RENDER_PARAM_OPENGL_FBO,&fbo},{MPV_RENDER_PARAM_FLIP_Y,&flip},{MPV_RENDER_PARAM_INVALID,nullptr}};glBindFramebuffer(GL_FRAMEBUFFER,static_cast<GLuint>(target));glViewport(0,0,width,height);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    PrepareVideoGl();(void)mpv_render_context_update(render);mpv_render_context_render(render,params);glBindFramebuffer(GL_FRAMEBUFFER,static_cast<GLuint>(target));glViewport(0,0,width,height);mpv_render_context_report_swap(render);++frames;

#endif
    }
};

std::unique_ptr<MoviePlayer> OpenMoviePlayer(const std::string& package,const std::string& member,bool direct,std::vector<std::uint8_t> bytes,std::string_view backend) {
 auto source=direct?std::make_unique<MovieStream>(package,member):std::make_unique<MovieStream>(std::move(bytes));
 const auto format=member.compare(0,7,"movies/")==0 ? (member.ends_with(".mp4")?"mov":"bink"):"";
 auto player=*format?std::make_unique<MpvMoviePlayer>(std::move(source),backend,format):std::make_unique<MpvMoviePlayer>(std::move(source),backend); player->Load("pal4cpk://movie"); return player;
}
}
