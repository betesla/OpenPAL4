#include "scene_audio.h"
#include "scene_audio_channel.h"
#include "core/resources/mounted_resource.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <atomic>
#include <climits>
#include <string>
namespace pal4::portable {
namespace { SceneAudio* activeScene=nullptr; bool sceneFocused=true; }
struct SceneAudio::State {
    Mix_Chunk* chunk{};Mix_Chunk view{};int channel{-1},backgroundVolume{-1},channelVolume{-1};bool manualPaused{};std::optional<std::uint64_t> pendingSeek;std::atomic<std::uint64_t> frames{};
    static void effect(int,void*,int length,void* userdata) noexcept {
        if(length>0)static_cast<State*>(userdata)->frames.fetch_add(static_cast<std::uint64_t>(length)/4,std::memory_order_relaxed);
    }
};
SceneAudio::SceneAudio():state_(std::make_unique<State>()){}
SceneAudio::~SceneAudio(){stop();}
bool SceneAudio::start(std::string_view logical){
    stop();
    int rate=0,channels=0;Uint16 format=0;
    if(!Mix_QuerySpec(&rate,&format,&channels) || rate!=48000 || channels!=2 || format!=AUDIO_S16SYS)return false;
    if(!logical.starts_with("scene-audio/") || logical.size()>200 || !logical.ends_with(".mp3") || logical.find("..")!=logical.npos || logical.find('\\')!=logical.npos)return false;
    auto file=gameResources.open(logical);if(!file || !file.size || file.size>32u*1024*1024)return false;
    auto data=file.bytes(32u*1024*1024);if(data.size()>INT_MAX)return false;
    auto* rw=SDL_RWFromConstMem(data.data(),static_cast<int>(data.size()));if(!rw)return false;
    auto* chunk=Mix_LoadWAV_RW(rw,1);if(!chunk)return false;
    int channel=-1;for(int i=0;i<Mix_AllocateChannels(-1);++i)if(!Mix_Playing(i)){channel=i;break;}
    if(channel<0){Mix_FreeChunk(chunk);return false;}
    int expected=-1;
    if(!sceneAudioReservedChannel.compare_exchange_strong(expected,channel)){Mix_FreeChunk(chunk);return false;}
    state_->chunk=chunk;state_->channel=channel;state_->channelVolume=Mix_Volume(channel,-1);
    Mix_Volume(channel,MIX_MAX_VOLUME);state_->frames.store(0,std::memory_order_relaxed);
    if(!Mix_RegisterEffect(channel,&State::effect,nullptr,state_.get()) || Mix_PlayChannel(channel,chunk,0)<0){stop();return false;}
    // The scene owns a dedicated sample channel. Silence only the underlying
    // field-music bus, not dialogue/effects or the persisted volume setting.
    if(Mix_PlayingMusic())state_->backgroundVolume=Mix_VolumeMusic(0);
    activeScene=this;state_->manualPaused=false;
    if(!sceneFocused)transport(true);
    return true;
}
std::optional<std::uint64_t> SceneAudio::milliseconds(){
    if(state_->channel<0 || !Mix_Playing(state_->channel))return {};
    return state_->frames.load(std::memory_order_relaxed)/48;
}
bool SceneAudio::gain(unsigned percent){
    if(percent>100 || state_->channel<0 || !state_->chunk)return false;
    Mix_Volume(state_->channel,static_cast<int>((percent*MIX_MAX_VOLUME+50)/100));return true;
}
bool SceneAudio::pause(bool paused){state_->manualPaused=paused;return transport(paused || !sceneFocused);}
void SceneAudioFocus(bool focused){sceneFocused=focused;if(activeScene)activeScene->transport(activeScene->state_->manualPaused || !focused);}
bool SceneAudio::transport(bool paused){
    if(state_->channel<0 || !Mix_Playing(state_->channel))return false;
    if(paused){Mix_Pause(state_->channel);return true;}
    if(state_->pendingSeek){
        const auto target=*state_->pendingSeek;state_->pendingSeek.reset();
        // Resume request is the first point at which audio may start again.
        Mix_HaltChannel(state_->channel);Mix_UnregisterAllEffects(state_->channel);
        const auto frame=target*48;state_->view=*state_->chunk;state_->view.allocated=0;
        state_->view.abuf=state_->chunk->abuf+frame*4;state_->view.alen=state_->chunk->alen-static_cast<Uint32>(frame*4);
        state_->frames.store(frame,std::memory_order_relaxed);
        if(!Mix_RegisterEffect(state_->channel,&State::effect,nullptr,state_.get()) || Mix_PlayChannel(state_->channel,&state_->view,0)<0){stop();return false;}
        return true;
    }
    Mix_Resume(state_->channel);return true;
}
bool SceneAudio::seek(std::uint64_t milliseconds){
    auto& s=*state_;
    if(s.channel<0 || !s.chunk || milliseconds>UINT64_MAX/48)return false;
    const auto frame=milliseconds*48;
    if(frame>UINT64_MAX/4 || frame*4>=s.chunk->alen)return false;
    if(Mix_Paused(s.channel)!=0){s.pendingSeek=milliseconds;s.frames.store(frame,std::memory_order_relaxed);return true;}
    s.pendingSeek.reset();
    Mix_HaltChannel(s.channel);Mix_UnregisterAllEffects(s.channel);
    s.view=*s.chunk;s.view.allocated=0;s.view.abuf=s.chunk->abuf+frame*4;s.view.alen=s.chunk->alen-static_cast<Uint32>(frame*4);
    s.frames.store(frame,std::memory_order_relaxed);
    if(!Mix_RegisterEffect(s.channel,&State::effect,nullptr,&s) || Mix_PlayChannel(s.channel,&s.view,0)<0){stop();return false;}
    return true;
}
void SceneAudio::stop() noexcept {
    if(activeScene==this)activeScene=nullptr;
    if(state_->backgroundVolume>=0){
        if(Mix_VolumeMusic(-1)==0)Mix_VolumeMusic(state_->backgroundVolume);
        state_->backgroundVolume=-1;
    }
    state_->pendingSeek.reset();if(state_->channel>=0){Mix_HaltChannel(state_->channel);Mix_UnregisterAllEffects(state_->channel);if(state_->channelVolume>=0)Mix_Volume(state_->channel,state_->channelVolume);state_->channelVolume=-1;sceneAudioReservedChannel.store(-1,std::memory_order_relaxed);state_->channel=-1;}if(state_->chunk){Mix_FreeChunk(state_->chunk);state_->chunk=nullptr;}}
}
