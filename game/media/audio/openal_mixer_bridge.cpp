#include "openal_mixer_bridge.h"
#include "media/audio/focus_output.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <algorithm>
#include <stdexcept>
#include <mutex>

namespace pal4::sdl_game {
namespace {std::mutex postmix_mutex;bool postmix_owned{};}
portable::OpenAlLoopbackFormat OpenAlMixerBridge::MixerFormat(){
    int rate{},channels{};Uint16 format{};
    if(!Mix_QuerySpec(&rate,&format,&channels) || format!=AUDIO_S16SYS || rate<=0 || (channels!=1 && channels!=2))
        throw std::runtime_error("OpenAL loopback requires an open S16 mono or stereo SDL mixer");
    return {rate,channels};
}
OpenAlMixerBridge::OpenAlMixerBridge(portable::OpenAlLoopbackFormat format,Render render,void* owner)
    :format_(format),render_(render),owner_(owner){
    const auto actual=MixerFormat();
    if(!render || !owner || format.sample_rate!=actual.sample_rate || format.channels!=actual.channels)
        throw std::invalid_argument("OpenAL loopback mixer format or renderer mismatch");
    std::lock_guard lock(postmix_mutex);
    if(postmix_owned)throw std::logic_error("OpenAL mixer postmix already owned");
    Mix_SetPostMix(&Callback,this);postmix_owned=true;
}
OpenAlMixerBridge::~OpenAlMixerBridge(){std::lock_guard lock(postmix_mutex);Mix_SetPostMix(nullptr,nullptr);postmix_owned=false;}
void OpenAlMixerBridge::Callback(void* userdata,unsigned char* stream,int length) noexcept{
    static_cast<OpenAlMixerBridge*>(userdata)->Mix(stream,length);
}
void OpenAlMixerBridge::Mix(unsigned char* stream,int length) noexcept{
    if(paused_.load(std::memory_order_acquire))return;
    const int frame_bytes=format_.channels*static_cast<int>(sizeof(std::int16_t));
    while(length>=frame_bytes){
        const int frames=std::min(length/frame_bytes,static_cast<int>(buffer_.size())/format_.channels);
        render_(owner_,buffer_.data(),frames);
        const int bytes=frames*frame_bytes;
        if(!pal4::audio::mutedByFocus.load(std::memory_order_relaxed))
            SDL_MixAudioFormat(stream,reinterpret_cast<const Uint8*>(buffer_.data()),AUDIO_S16SYS,bytes,SDL_MIX_MAXVOLUME);
        stream+=bytes;length-=bytes;
    }
}
}
