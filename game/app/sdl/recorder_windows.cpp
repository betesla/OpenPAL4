#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "app/sdl/recorder_codec.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace pal4::sdl_game::recording {
namespace {
void check(HRESULT hr){if(FAILED(hr))throw std::runtime_error("Media Foundation AVC");}
struct Apartment {
    Apartment(){check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));}
    ~Apartment(){CoUninitialize();}
};
struct Library {
    HMODULE h;
    explicit Library(const wchar_t* dll):h(LoadLibraryExW(dll,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){
        if(!h)throw std::runtime_error("Media Foundation missing");
    }
    ~Library(){FreeLibrary(h);}
    template<typename T> T get(const char* name){
        auto p=GetProcAddress(h,name);
        if(!p)throw std::runtime_error("Media Foundation unavailable");
        return reinterpret_cast<T>(p);
    }
};
struct Platform {
    Apartment apartment;
    Library plat{L"mfplat.dll"},rw{L"mfreadwrite.dll"};
    decltype(&MFShutdown) shutdown=plat.get<decltype(&MFShutdown)>("MFShutdown");
    Platform(){check(plat.get<decltype(&MFStartup)>("MFStartup")(MF_VERSION,MFSTARTUP_FULL));}
    ~Platform(){shutdown();}
};
template<class T> struct Ref {
    T* p{};
    Ref()=default;
    Ref(const Ref&)=delete;
    ~Ref(){if(p)p->Release();}
    T* operator->()const{return p;}
};
struct Writer final: Codec {
    Platform mf;
    Ref<IMFSinkWriter> sink;
    DWORD track{};
    int w,h;
    Writer(const std::filesystem::path& path,int width,int height,int rate):w(width),h(height){
        check(mf.rw.get<decltype(&MFCreateSinkWriterFromURL)>("MFCreateSinkWriterFromURL")(
            path.c_str(),nullptr,nullptr,&sink.p));
        auto type=[&](Ref<IMFMediaType>& t,const GUID& subtype){
            check(mf.plat.get<decltype(&MFCreateMediaType)>("MFCreateMediaType")(&t.p));
            check(t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
            check(t->SetGUID(MF_MT_SUBTYPE,subtype));
            check(t->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
            check(MFSetAttributeSize(t.p,MF_MT_FRAME_SIZE,w,h));
            check(MFSetAttributeRatio(t.p,MF_MT_FRAME_RATE,rate,1));
            check(MFSetAttributeRatio(t.p,MF_MT_PIXEL_ASPECT_RATIO,1,1));
        };
        Ref<IMFMediaType> output,input;
        type(output,MFVideoFormat_H264);
        check(output->SetUINT32(MF_MT_AVG_BITRATE,bitrate));
        check(sink->AddStream(output.p,&track));
        type(input,MFVideoFormat_NV12);
        check(input->SetUINT32(MF_MT_DEFAULT_STRIDE,w));
        check(sink->SetInputMediaType(track,input.p,nullptr));
        check(sink->BeginWriting());
    }
    void write(const Frame& frame,std::int64_t duration) override {
        const DWORD bytes=DWORD(w*h*3/2);
        Ref<IMFMediaBuffer> b;
        check(mf.plat.get<decltype(&MFCreateMemoryBuffer)>("MFCreateMemoryBuffer")(bytes,&b.p));
        BYTE* p{};
        check(b->Lock(&p,nullptr,nullptr));
        try {Yuv(frame,w,h,p,bytes);}catch(...){b->Unlock();throw;}
        check(b->Unlock());
        check(b->SetCurrentLength(bytes));
        Ref<IMFSample> sample;
        check(mf.plat.get<decltype(&MFCreateSample)>("MFCreateSample")(&sample.p));
        check(sample->AddBuffer(b.p));
        check(sample->SetSampleTime(frame.us*10));
        check(sample->SetSampleDuration(duration*10));
        check(sink->WriteSample(track,sample.p));
    }
    void finish() override {check(sink->Finalize());}
};
}
std::unique_ptr<Codec> OpenEncoder(const std::filesystem::path& path,int w,int h,int rate){
    if(rate!=24 && rate!=30)throw std::invalid_argument("unsupported recording frame rate");
    return std::make_unique<Writer>(path,w,h,rate);
}
}
