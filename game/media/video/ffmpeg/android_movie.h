#pragma once
// Included only in the Android MOD player's decoder translation unit. Keep
// API 26 linkage: the custom data source entry points first shipped in API 28.
#include "core/resources/mounted_resource.h"
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <dlfcn.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>

namespace pal4::ffmpeg::system_movie {
inline void need(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
struct Sources {
    // All pointers below are optional. Never use a URI, external path or a
    // writable file descriptor as a workaround on an older OS.
    void* library=dlopen("libmediandk.so",RTLD_LOCAL|RTLD_NOW);
    template<class T>T find(const char* symbol)const{
        return library?reinterpret_cast<T>(dlsym(library,symbol)):nullptr;
    }
    using DS=AMediaDataSource;
    using Read=ssize_t(*)(void*,off64_t,void*,size_t);
    DS* (*create)()=find<DS*(*)()>("AMediaDataSource_new");
    void (*release)(DS*)=find<void(*)(DS*)>("AMediaDataSource_delete");
    void (*user)(DS*,void*)=find<void(*)(DS*,void*)>("AMediaDataSource_setUserdata");
    void (*reader)(DS*,Read)=find<void(*)(DS*,Read)>("AMediaDataSource_setReadAt");
    void (*size)(DS*,ssize_t(*)(void*))=find<void(*)(DS*,ssize_t(*)(void*))>("AMediaDataSource_setGetSize");
    void (*close)(DS*,void(*)(void*))=find<void(*)(DS*,void(*)(void*))>("AMediaDataSource_setClose");
    media_status_t (*bind)(AMediaExtractor*,DS*)=find<media_status_t(*)(AMediaExtractor*,DS*)>("AMediaExtractor_setDataSourceCustom");
    explicit operator bool()const{return create&&release&&user&&reader&&size&&close&&bind;}
    ~Sources(){if(library)dlclose(library);}
};
inline const Sources& api(){static Sources functions;return functions;}
using Format=std::unique_ptr<AMediaFormat,decltype(&AMediaFormat_delete)>;
inline int field(AMediaFormat* info,const char* key,int fallback=0){
    int32_t out{};
    return AMediaFormat_getInt32(info,key,&out)?out:fallback;
}

struct Track {
    portable::MountedResource file;
    std::atomic_bool bad{},closed{};
    AMediaDataSource* data{};
    AMediaExtractor* extractor{};
    AMediaCodec* codec{};
    AImageReader* reader{};
    SwsContext* scaler{};
    std::vector<std::uint8_t> scratch[2];
    std::optional<MovieFrame> ready;
    bool started{},endInput{},endOutput{},imagePending{};
    int width{},height{},channels{},rate{};
    int colourStandard{},colourRange{};
    int64_t stamp{};
    Track()=default;
    Track(const Track&)=delete;
    ~Track(){
        if(started)AMediaCodec_stop(codec);
        if(codec)AMediaCodec_delete(codec);
        if(reader)AImageReader_delete(reader);
        sws_freeContext(scaler);
        if(extractor)AMediaExtractor_delete(extractor);
        if(data)api().release(data);
    }
    static ssize_t read(void* ptr,off64_t offset,void* dest,size_t size)noexcept{
        auto& s=*static_cast<Track*>(ptr);
        if(!size)return 0;
        if(s.closed||offset<0||static_cast<uint64_t>(offset)>=s.file.size)return -1;
        try{
            return static_cast<ssize_t>(s.file.read(static_cast<uint64_t>(offset),
                {static_cast<uint8_t*>(dest),std::min<size_t>(size,256u*1024u)}));
        }catch(...){s.bad=true;return -1;}
    }
    void open(const portable::MountedResource& mount,bool picture){
        file=mount;
        const auto& ops=api();
        need(bool(ops)&&file&&file.size<=uint64_t(std::numeric_limits<ssize_t>::max()),"no Android seekable media source");
        data=ops.create();
        extractor=AMediaExtractor_new();
        need(data&&extractor,"Android media allocation");
        ops.user(data,this);
        ops.reader(data,read);
        ops.size(data,[](void* ctx){return static_cast<ssize_t>(static_cast<Track*>(ctx)->file.size);});
        ops.close(data,[](void* ctx){static_cast<Track*>(ctx)->closed=true;});
        need(ops.bind(extractor,data)==AMEDIA_OK&&!bad,"Android MP4 extractor rejected stream");
        const auto tracks=AMediaExtractor_getTrackCount(extractor);
        need(tracks&&tracks<=16,"unsupported MP4 track count");
        for(size_t i=0;i<tracks;++i){
            Format f(AMediaExtractor_getTrackFormat(extractor,i),AMediaFormat_delete);
            const char* type{};
            if(!f||!AMediaFormat_getString(f.get(),"mime",&type)||!type)continue;
            const std::string_view mime(type);
            if(picture?(mime!="video/hevc"&&mime!="video/avc"):(mime!="audio/mp4a-latm"))continue;
            need(AMediaExtractor_selectTrack(extractor,i)==AMEDIA_OK,"cannot select MP4 track");
            codec=AMediaCodec_createDecoderByType(type);
            need(codec,"system decoder unavailable");
            ANativeWindow* surface{};
            if(picture){
                width=field(f.get(),"width");height=field(f.get(),"height");
                colourStandard=field(f.get(),"color-standard",height>=720?1:2);
                colourRange=field(f.get(),"color-range",2);
                need(width>0&&width<=4096&&height>0&&height<=4096&&!(width%2)&&!(height%2),"system video dimensions");
                need(AImageReader_new(width,height,AIMAGE_FORMAT_YUV_420_888,2,&reader)==AMEDIA_OK&&reader&&
                     AImageReader_getWindow(reader,&surface)==AMEDIA_OK&&surface,"no readable YUV output");
            }else{
                rate=field(f.get(),"sample-rate");channels=field(f.get(),"channel-count");
                AMediaFormat_setInt32(f.get(),"pcm-encoding",2);
            }
            need(AMediaCodec_configure(codec,f.get(),surface,nullptr,0)==AMEDIA_OK&&
                 AMediaCodec_start(codec)==AMEDIA_OK,"system decoder configuration rejected");
            started=true;
            return;
        }
        throw std::runtime_error("unsupported MP4 video or audio track");
    }
    bool feed(){
        if(endInput)return false;
        const auto idx=AMediaCodec_dequeueInputBuffer(codec,0);
        if(idx==AMEDIACODEC_INFO_TRY_AGAIN_LATER)return false;
        need(idx>=0,"system codec input failed");
        const auto pts=AMediaExtractor_getSampleTime(extractor);
        need(!bad,"media stream damaged");
        endInput=AMediaExtractor_getSampleTrackIndex(extractor)<0;
        size_t used{};
        if(!endInput){
            size_t capacity{};
            auto* buffer=AMediaCodec_getInputBuffer(codec,idx,&capacity);
            need(buffer&&capacity,"no system input buffer");
            const auto n=AMediaExtractor_readSampleData(extractor,buffer,capacity);
            need(!bad&&n>0&&size_t(n)<=capacity,"invalid MP4 packet");
            used=size_t(n);
            AMediaExtractor_advance(extractor);
        }
        need(AMediaCodec_queueInputBuffer(codec,idx,0,used,uint64_t(std::max<int64_t>(pts,0)),
             endInput?AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM:0)==AMEDIA_OK,"system codec input rejected");
        return true;
    }
    bool frame(){
        AImage* raw{};
        auto status=AImageReader_acquireNextImage(reader,&raw);
        if(status==AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE)return false;
        need(status==AMEDIA_OK&&raw,"no system video output");
        std::unique_ptr<AImage,decltype(&AImage_delete)> image(raw,AImage_delete);
        AImageCropRect crop{};
        need(AImage_getCropRect(raw,&crop)==AMEDIA_OK&&crop.left>=0&&crop.top>=0&&
             crop.right<=8192&&crop.bottom<=8192&&!(crop.left%2)&&!(crop.top%2)&&
             crop.right-crop.left==width&&crop.bottom-crop.top==height,"unexpected video crop");
        const uint8_t* planes[4]={};
        int strides[4]={};
        for(int i=0;i<3;++i){
            uint8_t* plane{};int bytes{},pixel{},stride{};
            need(AImage_getPlaneData(raw,i,&plane,&bytes)==AMEDIA_OK&&plane&&bytes>0&&
                 AImage_getPlaneRowStride(raw,i,&stride)==AMEDIA_OK&&stride>0&&
                 AImage_getPlanePixelStride(raw,i,&pixel)==AMEDIA_OK&&
                 (pixel==1||(i&&pixel==2)),"unavailable YUV planes");
            const int d=i?2:1,w=width/d,h=height/d;
            const int64_t start=int64_t(crop.top/d)*stride+crop.left/d*pixel;
            need(start+int64_t(h-1)*stride+(w-1)*pixel<bytes&&stride>=w*pixel,"short YUV plane");
            plane+=start;
            if(pixel==1){planes[i]=plane;strides[i]=stride;continue;}
            auto& v=scratch[i-1];v.resize(size_t(w)*h);
            for(int row=0;row<h;++row)for(int x=0;x<w;++x)v[size_t(row)*w+x]=plane[size_t(row)*stride+x*2];
            planes[i]=v.data();strides[i]=w;
        }
        scaler=sws_getCachedContext(scaler,width,height,AV_PIX_FMT_YUV420P,width,height,AV_PIX_FMT_RGBA,
                                    SWS_BILINEAR,nullptr,nullptr,nullptr);
        need(scaler,"no YUV to RGBA conversion");
        const auto* coeff=sws_getCoefficients(colourStandard==1?SWS_CS_ITU709:
                                              colourStandard==6?SWS_CS_BT2020:SWS_CS_ITU601);
        sws_setColorspaceDetails(scaler,coeff,colourRange==1,coeff,1,0,1<<16,1<<16);
        MovieFrame out{MovieFrame::Kind::video,double(stamp)/1e6,width,height,0,{}};
        out.bytes.resize(size_t(width)*height*4);
        uint8_t* dst[]={out.bytes.data(),nullptr,nullptr,nullptr};
        const int stride[]={width*4,0,0,0};
        need(sws_scale(scaler,planes,strides,0,height,dst,stride)==height,"YUV conversion failure");
        ready=std::move(out);imagePending=false;
        return true;
    }
    void sound(ssize_t idx,const AMediaCodecBufferInfo& info){
        size_t capacity{};
        const auto* pcm=AMediaCodec_getOutputBuffer(codec,idx,&capacity);
        need(pcm&&info.offset>=0&&size_t(info.offset)<=capacity&&size_t(info.size)<=capacity-size_t(info.offset)&&
             (channels==1||channels==2)&&rate>=8000&&rate<=192000&&info.size<=2*1024*1024&&info.size%(2*channels)==0,
             "unexpected system PCM");
        pcm+=info.offset;
        MovieFrame out{MovieFrame::Kind::audio,double(stamp)/1e6,0,0,rate,{}};
        if(channels==2)out.bytes.assign(pcm,pcm+info.size);
        else{
            out.bytes.resize(size_t(info.size)*2);
            for(int i=0;i<info.size;i+=2)for(int k=0;k<4;++k)out.bytes[2*i+k]=pcm[i+(k%2)];
        }
        ready=std::move(out);
    }
    bool pump(){
        if(ready)return false;
        if(imagePending)return frame();
        if(endOutput)return false;
        bool did=feed();
        AMediaCodecBufferInfo info{};
        auto idx=AMediaCodec_dequeueOutputBuffer(codec,&info,0);
        if(idx==AMEDIACODEC_INFO_TRY_AGAIN_LATER)return did;
        if(idx==AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)return true;
        if(idx==AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED){
            Format f(AMediaCodec_getOutputFormat(codec),AMediaFormat_delete);
            need(bool(f),"missing decoder output format");
            if(reader){
                colourStandard=field(f.get(),"color-standard",colourStandard);
                colourRange=field(f.get(),"color-range",colourRange);
            }else{
                channels=field(f.get(),"channel-count",channels);rate=field(f.get(),"sample-rate",rate);
                need(field(f.get(),"pcm-encoding",2)==2,"expected signed 16-bit PCM");
            }
            return true;
        }
        need(idx>=0&&info.size>=0,"system decoder output failed");
        stamp=std::max<int64_t>(0,info.presentationTimeUs);
        endOutput=info.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM;
        const bool payload=(info.size>0||(reader&&!endOutput))&&!(info.flags&AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG);
        if(payload&&!reader)sound(idx,info);
        imagePending=payload&&reader;
        need(AMediaCodec_releaseOutputBuffer(codec,idx,imagePending)==AMEDIA_OK,"system codec release failed");
        return true;
    }
    bool done()const{return endOutput&&!imagePending&&!ready;}
};
class Decoder {
    Track video,audio;
    unsigned idle{};
    bool seen{},heard{};
public:
    explicit Decoder(const portable::MountedResource& file){video.open(file,true);audio.open(file,false);}
    bool next(MovieFrame& out){
        for(int i=0;i<12;++i){
            const bool videoProgress=video.pump();
            const bool progress=audio.pump()||videoProgress;
            if(progress)idle=0;
            need(!video.bad&&!audio.bad,"mounted movie read failed");
            need(!video.done()||seen,"no decoded image track");
            need(!audio.done()||heard,"no decoded sound track");
            if(video.done()&&audio.done()){need(seen,"no decoded picture");return false;}
            if((video.done()||video.ready)&&(audio.done()||audio.ready)){
                const bool picture=video.ready&&(!audio.ready||video.ready->time<audio.ready->time);
                auto& item=picture?video.ready:audio.ready;
                out=std::move(*item);item.reset();seen|=picture;heard|=!picture;
                return true;
            }
            if(!progress)break;
        }
        need(++idle<240,"system decoder stalled");
        out.kind=MovieFrame::Kind::pending;
        return true;
    }
};
}
