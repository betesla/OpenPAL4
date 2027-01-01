#include "app/sdl/recorder_codec.h"
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>
#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <dlfcn.h>

namespace pal4::sdl_game::recording {
namespace {
void check(media_status_t rc){if(rc!=AMEDIA_OK)throw std::runtime_error("MediaCodec AVC");}
struct File {
    int fd;
    explicit File(const std::filesystem::path& path):
        fd(open(path.c_str(),O_RDWR|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600)){
        if(fd<0)throw std::runtime_error("open clip");
    }
    ~File(){close(fd);}
};
using Format=std::unique_ptr<AMediaFormat,decltype(&AMediaFormat_delete)>;
using Media=std::unique_ptr<AMediaCodec,decltype(&AMediaCodec_delete)>;
using Mux=std::unique_ptr<AMediaMuxer,decltype(&AMediaMuxer_delete)>;
using Clock=std::chrono::steady_clock;
struct Writer final: Codec {
    File file;
    Mux mux{AMediaMuxer_new(file.fd,AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4),AMediaMuxer_delete};
    Media codec{nullptr,AMediaCodec_delete};
    int w,h;
    ssize_t track=-1;
    bool planar{},eos{};
    std::int64_t end{},last=-1;
    Writer(const std::filesystem::path& path,int width,int height,int rate):file(path),w(width),h(height){
        if(!mux)throw std::runtime_error("MP4 unavailable");
        for(int layout:{21,19}) { // OMX YUV420SemiPlanar (NV12), YUV420Planar (I420)
            codec.reset(AMediaCodec_createEncoderByType("video/avc"));
            Format fmt(AMediaFormat_new(),AMediaFormat_delete);
            if(!codec||!fmt)break;
            AMediaFormat_setString(fmt.get(),"mime","video/avc");
            AMediaFormat_setInt32(fmt.get(),"width",w);
            AMediaFormat_setInt32(fmt.get(),"height",h);
            AMediaFormat_setInt32(fmt.get(),"color-format",layout);
            AMediaFormat_setInt32(fmt.get(),"bitrate",bitrate);
            AMediaFormat_setInt32(fmt.get(),"frame-rate",rate);
            AMediaFormat_setInt32(fmt.get(),"i-frame-interval",1);
            AMediaFormat_setInt32(fmt.get(),"profile",1); // AVC Baseline; no B frames
            if(AMediaCodec_configure(codec.get(),fmt.get(),nullptr,nullptr,AMEDIACODEC_CONFIGURE_FLAG_ENCODE)!=AMEDIA_OK||
               AMediaCodec_start(codec.get())!=AMEDIA_OK)continue;
            // API 28+ exposes negotiated stride. Don't guess flexible/tiled layouts.
            using Get=AMediaFormat*(*)(AMediaCodec*);
            if(auto get=reinterpret_cast<Get>(dlsym(RTLD_DEFAULT,"AMediaCodec_getInputFormat"))){
                Format f(get(codec.get()),AMediaFormat_delete);
                auto mismatch=[&](const char* k,int expected){
                    int32_t v{};
                    return f&&AMediaFormat_getInt32(f.get(),k,&v)&&v>0&&v!=expected;
                };
                if(mismatch("stride",w)||mismatch("slice-height",h)||mismatch("color-format",layout)){
                    AMediaCodec_stop(codec.get());
                    continue;
                }
            }
            planar=layout==19;
            return;
        }
        throw std::runtime_error("AVC layout unsupported");
    }
    ~Writer() override {AMediaCodec_stop(codec.get());}
    bool drain(int timeoutUs){
        AMediaCodecBufferInfo info{};
        const auto idx=AMediaCodec_dequeueOutputBuffer(codec.get(),&info,timeoutUs);
        if(idx==AMEDIACODEC_INFO_TRY_AGAIN_LATER)return false;
        if(idx==AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)return true;
        if(idx==AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED){
            Format fmt(AMediaCodec_getOutputFormat(codec.get()),AMediaFormat_delete);
            if(track!=-1||!fmt||(track=AMediaMuxer_addTrack(mux.get(),fmt.get()))<0)
                throw std::runtime_error("AVC track");
            check(AMediaMuxer_start(mux.get()));
            return true;
        }
        if(idx<0)throw std::runtime_error("AVC output");
        if(info.size>0&&!(info.flags&AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)){
            std::size_t capacity{};
            auto* data=AMediaCodec_getOutputBuffer(codec.get(),idx,&capacity);
            if(track<0||!data||info.offset<0||std::size_t(info.offset)+info.size>capacity||
               info.presentationTimeUs<=last||(info.flags&AMEDIACODEC_BUFFER_FLAG_PARTIAL_FRAME))
                throw std::runtime_error("AVC sample layout");
            check(AMediaMuxer_writeSampleData(mux.get(),track,data,&info));
            last=info.presentationTimeUs;
        }
        eos=(info.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)!=0;
        check(AMediaCodec_releaseOutputBuffer(codec.get(),idx,false));
        return true;
    }
    void input(const Frame* frame){
        auto deadline=Clock::now()+std::chrono::seconds(3);
        while(Clock::now()<deadline&&!eos){
            const auto idx=AMediaCodec_dequeueInputBuffer(codec.get(),10000);
            if(idx==AMEDIACODEC_INFO_TRY_AGAIN_LATER){drain(10000);continue;}
            if(idx<0)break;
            if(!frame){
                check(AMediaCodec_queueInputBuffer(codec.get(),idx,0,0,end,AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM));
                return;
            }
            std::size_t capacity{};
            auto* buf=AMediaCodec_getInputBuffer(codec.get(),idx,&capacity);
            Yuv(*frame,w,h,buf,capacity,planar);
            check(AMediaCodec_queueInputBuffer(codec.get(),idx,0,w*h*3/2,frame->us,0));
            for(int i=0;i<16&&drain(0);++i){}
            return;
        }
        throw std::runtime_error("AVC input timeout");
    }
    void write(const Frame& frame,std::int64_t duration) override {
        input(&frame);
        end=frame.us+duration;
    }
    void finish() override {
        input(nullptr);
        const auto deadline=Clock::now()+std::chrono::seconds(4);
        while(!eos&&Clock::now()<deadline)drain(20000);
        if(!eos||last<0)throw std::runtime_error("AVC incomplete");
        check(AMediaMuxer_stop(mux.get()));
    }
};
}
std::unique_ptr<Codec> OpenEncoder(const std::filesystem::path& path,int w,int h,int rate){
    if(rate!=24 && rate!=30)throw std::invalid_argument("unsupported recording frame rate");
    return std::make_unique<Writer>(path,w,h,rate);
}
}
