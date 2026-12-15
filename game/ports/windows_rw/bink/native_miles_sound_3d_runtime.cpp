#include "ports/windows_rw/bink/native_miles_sound_3d_runtime.h"
#include "ports/windows_rw/bink/native_miles_digital_driver.h"
#include "ports/windows_rw/bink/native_miles_3d_listener.h"
#include "media/audio/audio_3d_sample.h"
#include "media/audio/sound_asset.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cctype>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

static_assert(sizeof(void*)==4);
namespace pal4 {
namespace {
template<class T>T Export(void* library,const char* name){
    const auto p=GetProcAddress(static_cast<HMODULE>(library),name);
    if(!p)throw std::runtime_error(std::string("Missing Miles export: ")+name);
    return reinterpret_cast<T>(p);
}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
void* Ptr(unsigned p){return reinterpret_cast<void*>(p);}
float Float(unsigned p){return std::bit_cast<float>(p);}
std::string Filename(std::string_view path){
    constexpr std::string_view prefix="gamedata\\PALSound\\";
    // PAL4's floor table spells this directory "palSound", while other
    // callers use "PALSound". Preserve Windows asset-path semantics.
    if(path.size()>=prefix.size() && std::equal(prefix.begin(),prefix.end(),path.begin(),
        [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}))
        path.remove_prefix(prefix.size());
    if(path.size()<5u || !std::equal(path.end()-4,path.end(),".wav",[](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}))
        throw std::invalid_argument("Miles 3D sound requires a WAV filename");
    for(const unsigned char c:path.substr(0,path.size()-4u))
        if(!std::isalnum(c)&&c!='_'&&c!='-')throw std::invalid_argument("Miles 3D sound filename");
    return std::string(path);
}
}
class NativeMilesSound3dRuntime::Impl final {
public:
    using Allocate=void*(__stdcall*)(unsigned);
    using Command=void(__stdcall*)(void*);
    using Status=unsigned(__stdcall*)(void*);
    using SetFile=int(__stdcall*)(void*,const void*);
    using WavInfo=int(__stdcall*)(const void*,void*);
    using SetScalar=void(__stdcall*)(void*,float);
    using ReadScalar=float(__stdcall*)(void*);
    using SetWord=void(__stdcall*)(void*,unsigned);
    using SetVector=void(__stdcall*)(void*,float,float,float);
    using GetVector=void(__stdcall*)(void*,float*,float*,float*);
    using SetDistances=void(__stdcall*)(void*,float,float);
    using GetDistances=void(__stdcall*)(void*,float*,float*);
    using SetCone=void(__stdcall*)(void*,float,float,float);
    using SetVelocity=void(__stdcall*)(void*,float,float,float,float);
    std::filesystem::path root;NativeMilesDigitalDriver& driver;NativeMiles3dListener& listener;
    portable::SoundReader sound_archive;
    void* creating_driver;unsigned creating_provider,next_id{1u};float volume{1.f};
    const bool silent;
    Allocate allocate;Command release,end,stop,resume,start;
    Status status,loop_count;SetFile set_file;WavInfo wav_info;SetScalar set_volume;ReadScalar get_volume;
    SetWord set_loop,auto_update;SetVector set_position;GetVector get_position;
    SetDistances set_distances;GetDistances get_distances;SetCone set_cone;SetVelocity set_velocity;
    struct Voice final:IAudio3DSamplePlayRuntime {
        Impl& owner;Audio3DSampleState state{};std::vector<char> bytes;
        std::string filename,path;unsigned wav_failure{};bool suspended{};
        explicit Voice(Impl& p):owner(p){(void)Audio3DSample::Initialize(state,Address(&p),*this);}
        ~Voice(){(void)Audio3DSample::Cleanup(state,*this);}
        bool Playing(){
            if(owner.silent)return !suspended && state.loop_count==0u;
            return Audio3DSample::IsPlaying(state,*this);
        }
        void Require(unsigned sample)const{if(!sample||sample!=state.sample)throw std::invalid_argument("Miles 3D sample owner");}
        std::array<unsigned,3> DefaultVector()override{return {};}
        void InitializePath(Audio3DSampleState& s)override{s.path={};}
        unsigned CleanupPath(Audio3DSampleState& s)override{path.clear();s.path={};return 0u;}
        void Stop(Audio3DSampleState& s)override{(void)Audio3DSample::Stop(s,*this);}
        unsigned FileCrc(unsigned f)override{if(f!=Address(this))throw std::invalid_argument("Miles WAV owner");return f;}
        void ReleasePoolFile(unsigned f)override{if(f!=Address(this))throw std::invalid_argument("Miles WAV release owner");bytes.clear();}
        unsigned FreeObject(unsigned)override{throw std::logic_error("Miles voice storage is owned by its host container");}
        void EndMiles3DSample(unsigned s)override{Require(s);owner.end(Ptr(s));}
        unsigned RecycleMiles3DSample(unsigned s)override{Require(s);owner.release(Ptr(s));return 0u;}
        unsigned StopMiles3DSample(unsigned s)override{Require(s);owner.stop(Ptr(s));return 0u;}
        unsigned ResumeMiles3DSample(unsigned s)override{Require(s);owner.resume(Ptr(s));return 0u;}
        unsigned Miles3DSampleStatus(unsigned s)override{if(!s)return 0u;Require(s);return owner.status(Ptr(s));}
        float SampleMasterVolume()override{return owner.volume;}
        unsigned SetMiles3DSampleVolume(unsigned s,unsigned v)override{Require(s);owner.set_volume(Ptr(s),Float(v));return 0u;}
        unsigned SetMiles3DPosition(unsigned s,unsigned x,unsigned y,unsigned z)override{Require(s);owner.set_position(Ptr(s),Float(x),Float(y),Float(z));return 0u;}
        std::string FilePath(unsigned f)override{if(f!=Address(this))throw std::invalid_argument("Miles WAV path owner");return filename;}
        unsigned AddPoolFile(std::string_view requested)override{
            filename.assign(requested);const auto file=owner.root/"gamedata"/"PALSound"/Filename(requested);
            if(owner.sound_archive){
                const auto data=owner.sound_archive("gamedata\\PALSound\\"+Filename(requested));
                bytes.assign(data.begin(),data.end());
                if(bytes.empty())throw std::runtime_error("Miles 3D WAV missing: "+file.string());
                return Address(this);
            }
            std::ifstream in(file,std::ios::binary);if(!in)throw std::runtime_error("Miles 3D WAV missing: "+file.string());
            bytes.assign(std::istreambuf_iterator<char>(in),{});
            if(bytes.empty()||in.bad())throw std::runtime_error("Miles 3D WAV cannot be read: "+file.string());
            return Address(this);
        }
        unsigned FileData(unsigned f)override{if(f!=Address(this)||bytes.empty())throw std::invalid_argument("Miles WAV data owner");return Address(bytes.data());}
        bool ReadWavInfo(unsigned data,unsigned& channels)override{
            if(data!=Address(bytes.data()))throw std::invalid_argument("Miles WAV-info data owner");
            // AIL_WAV_info owns its output ABI. Original65C424 reads channels
            // at+20; reserve an opaque oversized buffer rather than copy a SDK.
            alignas(4)std::array<unsigned,32> info{};
            const auto result=owner.wav_info(Ptr(data),info.data());channels=info[5];return result!=0;
        }
        void LogWavFailure(unsigned code)override{wav_failure=code;}
        void ReleaseMiles3DSample(unsigned s)override{Require(s);owner.release(Ptr(s));}
        bool SetMiles3DSampleFile(unsigned s,unsigned data)override{Require(s);return owner.set_file(Ptr(s),Ptr(data))!=0;}
        void SetMiles3DSampleLoop(unsigned s,unsigned count)override{Require(s);owner.set_loop(Ptr(s),count);}
        void SetMiles3DSampleDistances(unsigned s,unsigned max,unsigned min)override{Require(s);owner.set_distances(Ptr(s),Float(max),Float(min));}
        void SetMiles3DSampleCone(unsigned s,unsigned a,unsigned b,unsigned c)override{Require(s);owner.set_cone(Ptr(s),Float(a),Float(b),Float(c));}
        void SetMiles3DVelocity(unsigned s,unsigned x,unsigned y,unsigned z,unsigned scale)override{Require(s);owner.set_velocity(Ptr(s),Float(x),Float(y),Float(z),Float(scale));}
        void AutoUpdateMiles3DPosition(unsigned s,unsigned enabled)override{Require(s);owner.auto_update(Ptr(s),enabled);}
        void StartMiles3DSample(unsigned s)override{Require(s);owner.start(Ptr(s));}
        std::uint64_t PerformanceCounter()override{LARGE_INTEGER v{};if(!QueryPerformanceCounter(&v))throw std::runtime_error("Miles playback counter");return v.QuadPart;}
        void AssignPath(Audio3DSampleState& s,std::string_view text)override{path.assign(text);s.path.data=Address(path.c_str());s.path.length=static_cast<unsigned>(path.size());s.path.capacity=static_cast<unsigned>(path.capacity());}
    };
    std::map<unsigned,std::unique_ptr<Voice>> voices;
    Impl(std::filesystem::path p,NativeMilesDigitalDriver& d,NativeMiles3dListener& l):root(std::move(p)),driver(d),listener(l),
        creating_driver(d.Handle()),creating_provider(l.Provider()),silent(d.Silent()),
        allocate(Export<Allocate>(d.Library(),"_AIL_allocate_3D_sample_handle@4")),
        release(Export<Command>(d.Library(),"_AIL_release_3D_sample_handle@4")),
        end(Export<Command>(d.Library(),"_AIL_end_3D_sample@4")),stop(Export<Command>(d.Library(),"_AIL_stop_3D_sample@4")),
        resume(Export<Command>(d.Library(),"_AIL_resume_3D_sample@4")),start(Export<Command>(d.Library(),"_AIL_start_3D_sample@4")),
        status(Export<Status>(d.Library(),"_AIL_3D_sample_status@4")),loop_count(Export<Status>(d.Library(),"_AIL_3D_sample_loop_count@4")),
        set_file(Export<SetFile>(d.Library(),"_AIL_set_3D_sample_file@8")),wav_info(Export<WavInfo>(d.Library(),"_AIL_WAV_info@8")),
        set_volume(Export<SetScalar>(d.Library(),"_AIL_set_3D_sample_volume@8")),get_volume(Export<ReadScalar>(d.Library(),"_AIL_3D_sample_volume@4")),
        set_loop(Export<SetWord>(d.Library(),"_AIL_set_3D_sample_loop_count@8")),auto_update(Export<SetWord>(d.Library(),"_AIL_auto_update_3D_position@8")),
        set_position(Export<SetVector>(d.Library(),"_AIL_set_3D_position@16")),get_position(Export<GetVector>(d.Library(),"_AIL_3D_position@16")),
        set_distances(Export<SetDistances>(d.Library(),"_AIL_set_3D_sample_distances@12")),get_distances(Export<GetDistances>(d.Library(),"_AIL_3D_sample_distances@12")),
        set_cone(Export<SetCone>(d.Library(),"_AIL_set_3D_sample_cone@16")),set_velocity(Export<SetVelocity>(d.Library(),"_AIL_set_3D_velocity@20")){RequireLive();sound_archive=portable::OpenOriginalSoundArchive(root/"gamedata",false);}
    void RequireLive()const{
        if(silent ? !(driver.Silent() && listener.Opened()) :
            (!creating_driver || driver.Handle()!=creating_driver || !listener.Opened() || listener.Provider()!=creating_provider))
            throw std::logic_error("Miles 3D creating driver/provider retired or replaced");
    }
    Voice& Find(unsigned id)const{const auto i=voices.find(id);if(i==voices.end())throw std::invalid_argument("Miles 3D voice identity");return *i->second;}
};
NativeMilesSound3dRuntime::NativeMilesSound3dRuntime(std::filesystem::path root,NativeMilesDigitalDriver& d,NativeMiles3dListener& l):impl_(std::make_unique<Impl>(std::move(root),d,l)){}
NativeMilesSound3dRuntime::~NativeMilesSound3dRuntime(){StopAll();}
unsigned NativeMilesSound3dRuntime::PlayNamedSound(std::string_view path,const std::array<float,3>& position,unsigned loop,float max,float min){
    auto& p=*impl_;p.RequireLive();(void)Filename(path);
    if(!std::isfinite(max)||!std::isfinite(min)||max<min||min<0.f||!std::all_of(position.begin(),position.end(),[](float v){return std::isfinite(v);}))throw std::invalid_argument("Miles 3D spatial arguments");
    auto voice=std::make_unique<Impl::Voice>(p);
    for(unsigned i=0;i<3u;++i)voice->state.vector24[i]=std::bit_cast<unsigned>(position[i]);
    if(p.silent){
        voice->state.loop_count=loop;
    }else{
        const auto handle=p.allocate(p.creating_provider);
        if(!handle)throw std::runtime_error("Miles cannot allocate 3D sample: "+p.driver.LastError());
        const auto result=Audio3DSample::PlayWithDistances(voice->state,Address(handle),std::string(path).c_str(),&p,loop,std::bit_cast<unsigned>(max),std::bit_cast<unsigned>(min),*voice);
        if(result)throw std::runtime_error("Miles 3D sample play failed: "+std::to_string(result)+" WAV="+std::to_string(voice->wav_failure)+" "+p.driver.LastError());
    }
    const auto id=p.next_id++;if(!id)throw std::overflow_error("Miles 3D voice IDs exhausted");p.voices.emplace(id,std::move(voice));return id;
}
void NativeMilesSound3dRuntime::Update(){auto& p=*impl_;if(p.voices.empty())return;p.RequireLive();for(auto i=p.voices.begin();i!=p.voices.end();)if(!i->second->suspended&&!i->second->Playing())i=p.voices.erase(i);else ++i;}
bool NativeMilesSound3dRuntime::Exists(unsigned id)const{return impl_->voices.contains(id);}
bool NativeMilesSound3dRuntime::IsPlaying(unsigned id)const{auto& p=*impl_;const auto i=p.voices.find(id);if(i==p.voices.end())return false;p.RequireLive();return i->second->Playing();}
bool NativeMilesSound3dRuntime::Suspend(unsigned id){auto& p=*impl_;const auto i=p.voices.find(id);if(i==p.voices.end())return false;p.RequireLive();if(!p.silent)(void)Audio3DSample::StopImmediate(i->second->state,*i->second);i->second->suspended=true;return true;}
bool NativeMilesSound3dRuntime::Resume(unsigned id){auto& p=*impl_;const auto i=p.voices.find(id);if(i==p.voices.end())return false;p.RequireLive();(void)Audio3DSample::Resume(i->second->state,*i->second);i->second->suspended=false;return true;}
bool NativeMilesSound3dRuntime::Stop(unsigned id){auto& p=*impl_;const auto i=p.voices.find(id);if(i==p.voices.end())return false;p.RequireLive();p.voices.erase(i);return true;}
void NativeMilesSound3dRuntime::StopAll(){auto& p=*impl_;if(!p.voices.empty())p.RequireLive();p.voices.clear();}
bool NativeMilesSound3dRuntime::SetPosition(unsigned id,const std::array<float,3>& position){auto& p=*impl_;p.RequireLive();const auto i=p.voices.find(id);if(i==p.voices.end())return false;std::array<unsigned,3> bits{};for(unsigned j=0;j<3u;++j){if(!std::isfinite(position[j]))throw std::invalid_argument("Miles 3D position");bits[j]=std::bit_cast<unsigned>(position[j]);}if(p.silent)i->second->state.vector24=bits;else (void)Audio3DSample::SetPosition(i->second->state,bits,*i->second);return true;}
void NativeMilesSound3dRuntime::SetVolume(float value){if(!std::isfinite(value)||value<0.f||value>1.f)throw std::invalid_argument("Miles 3D volume");auto& p=*impl_;p.RequireLive();p.volume=value;for(auto& [id,v]:p.voices)(void)Audio3DSample::ApplyVolume(v->state,*v);}
std::size_t NativeMilesSound3dRuntime::ActiveCount()const noexcept{return impl_->voices.size();}
NativeMiles3dSampleObservation NativeMilesSound3dRuntime::Inspect(unsigned id)const{const auto& p=*impl_;p.RequireLive();if(p.silent)throw std::logic_error("Miles 3D observation requires a real sample");const auto& v=p.Find(id);auto* h=Ptr(v.state.sample);NativeMiles3dSampleObservation out;out.status=p.status(h);out.loop_count=p.loop_count(h);p.get_position(h,&out.miles_position[0],&out.miles_position[1],&out.miles_position[2]);p.get_distances(h,&out.distances[0],&out.distances[1]);out.volume=p.get_volume(h);return out;}
}
