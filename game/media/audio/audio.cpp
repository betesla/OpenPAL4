#include "audio.h"
#include "core/resources/read_reserve.h"
#include "music_stream.h"
#include "media/audio/dialogue_gain.h"
#include "media/audio/scene_audio_channel.h"
#include <atomic>
#include <SDL.h>
#include <SDL_mixer.h>
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
#include "ports/switch/music_clock.h"
#endif
#include <climits>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <ostream>
#include <stdexcept>
namespace pal4::sdl_game {
namespace {
void Check(bool value){if(!value)throw std::runtime_error(std::string("SDL audio: ")+Mix_GetError());}
}
struct Audio::Impl {
    struct Sample {
        Mix_Chunk* chunk{};int channel=-1;std::uint64_t generation{};portable::SoundServices* owner{};bool task_paused{};
        bool dialogue{};
        int dialogue_volume{MIX_MAX_VOLUME};
        std::atomic<unsigned> gain{100};
        std::atomic<std::uint64_t> rendered_frames{0};
        static void Effect(int,void* data,int bytes,void* context) noexcept {
            auto& self=*static_cast<Sample*>(context);
            if(bytes<=0)return;
            portable::ApplyDialogueGain(data,static_cast<std::size_t>(bytes),self.gain.load(std::memory_order_relaxed));
            self.rendered_frames.fetch_add(static_cast<std::uint64_t>(bytes)/4,std::memory_order_relaxed);
        }
        void RefreshVoice(){
            if(!dialogue)return;
            const auto scale=owner->DialogueGain();
            const auto volume=static_cast<int>(std::lround(std::min(scale,1.f)*MIX_MAX_VOLUME));
            if(dialogue_volume!=volume){
                Mix_VolumeChunk(chunk,volume);
                dialogue_volume=volume;
            }
            gain.store(static_cast<unsigned>(std::lround(std::max(scale,1.f)*100.f)),std::memory_order_relaxed);
        }
        ~Sample(){if(channel>=0){Mix_HaltChannel(channel);Mix_UnregisterAllEffects(channel);}if(chunk)Mix_FreeChunk(chunk);}
    };
    std::string music_member;
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
    SwitchMusicClock clock;
#endif
    AudioBindings bindings;Mix_Music* music{};std::unique_ptr<MusicStream> music_stream;std::vector<std::uint8_t> music_bytes;std::uint32_t music_last_tick{};bool app_paused{},music_paused{},opened{},initialized{};
    std::map<std::uint32_t,std::unique_ptr<Sample>> samples;
    std::array<int,32> movie_channel_volumes{};
    int movie_music_volume{};
    bool movie_muted{};
    explicit Impl(AudioBindings b):bindings(std::move(b)){
        if(!bindings.trace || !bindings.sound_owner || !bindings.sound_generation || !bindings.music_generation || !bindings.music_finished)throw std::invalid_argument("incomplete audio bindings");
#ifndef PAL4_OHOS
        Check(SDL_InitSubSystem(SDL_INIT_AUDIO)==0);initialized=true;
        try{
            Check((Mix_Init(MIX_INIT_MP3)&MIX_INIT_MP3)!=0);
            Check(Mix_OpenAudio(48000,AUDIO_S16SYS,2,1024)==0);opened=true;
            Check(Mix_AllocateChannels(32)==32);
#else
        // HarmonyOS uses one process-lifetime mixer opened by
        // EnsurePersistentAudioMixer(); recreating OHAudioRenderer crashes.
        Check(Mix_AllocateChannels(32)==32);
#endif
            if(bindings.levels){
                const auto volume=[&](unsigned index){const float value=(*bindings.levels)[index];if(!std::isfinite(value))throw std::runtime_error("invalid saved audio level");return static_cast<int>(std::clamp(value,0.0f,1.0f)*MIX_MAX_VOLUME);};
                Mix_VolumeMusic(volume(0));Mix_Volume(-1,volume(1));
            }
            (*bindings.trace)<<"audio mixer opened rate=48000 channels=2 sound_slots=32"<<std::endl;
#ifndef PAL4_OHOS
        }
        catch(...){if(opened)Mix_CloseAudio();Mix_Quit();SDL_QuitSubSystem(SDL_INIT_AUDIO);throw;}
#endif
    }
#ifndef PAL4_OHOS
    ~Impl(){samples.clear();music_stream.reset();Mix_HaltMusic();if(music)Mix_FreeMusic(music);if(opened)Mix_CloseAudio();Mix_Quit();if(initialized)SDL_QuitSubSystem(SDL_INIT_AUDIO);}
#else
    ~Impl(){samples.clear();music_stream.reset();Mix_HaltMusic();if(music)Mix_FreeMusic(music);}
#endif
    void MusicPause(){
        const bool paused=app_paused||music_paused;
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
        clock.Pause(paused);
#endif
        if(paused)Mix_PauseMusic();else Mix_ResumeMusic();
    }
    bool Owns(const Sample& sample,std::uint32_t handle)const{
        return bindings.sound_owner()==sample.owner && bindings.sound_generation()==sample.generation &&
            sample.owner && sample.owner->SampleExists(handle);
    }
};
Audio::Audio(AudioBindings bindings):impl_(std::make_unique<Impl>(std::move(bindings))){}
Audio::~Audio()=default;
void Audio::MuteForMovie(bool muted) noexcept {
    auto& s=*impl_;
    if(s.movie_muted==muted)return;
    s.movie_muted=muted;
    if(muted){
        s.movie_music_volume=Mix_VolumeMusic(0);
        for(std::size_t i=0;i<s.movie_channel_volumes.size();++i)
            s.movie_channel_volumes[i]=Mix_Volume(static_cast<int>(i),0);
    }else{
        Mix_VolumeMusic(s.movie_music_volume);
        for(std::size_t i=0;i<s.movie_channel_volumes.size();++i)
            Mix_Volume(static_cast<int>(i),s.movie_channel_volumes[i]);
    }
}
void Audio::PlayMusic(std::vector<std::uint8_t> bytes,const portable::MusicPlayback& command){
    PlayMusic(std::move(bytes),command,~std::uint64_t{0});
}
void Audio::PlayMusic(std::vector<std::uint8_t> bytes,const portable::MusicPlayback& command,std::uint64_t operation){
    if(bytes.size()>INT_MAX)throw std::runtime_error("music exceeds mixer memory limit");
    if(!operation)throw std::invalid_argument("music operation owner is zero");
    auto& s=*impl_;auto* rw=SDL_RWFromConstMem(bytes.data(),static_cast<int>(bytes.size()));Check(rw!=nullptr);
    auto suffix=command.member.size()>=4?command.member.substr(command.member.size()-4):std::string{};
    std::transform(suffix.begin(),suffix.end(),suffix.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    // Some original MP3 members start with padding, so SDL's byte-sniffing
    // cannot identify them. The package member name supplies the real format.
    auto* next=suffix==".mp3"?Mix_LoadMUSType_RW(rw,MUS_MP3,1):Mix_LoadMUS_RW(rw,1);Check(next!=nullptr);
    s.music_stream.reset();Mix_HaltMusic();if(s.music)Mix_FreeMusic(s.music);s.music=next;
    if(auto* pool=pal4::portable::reserve::Bank::current)pool->recycle(s.music_bytes);
    s.music_bytes=std::move(bytes);s.music_paused=false;
    const int loops=command.loop?-1:0;
    const int fade=int(command.fade_in_seconds*1000);
    // Start at the saved position under the mixer lock; never play a burst
    // of the intro before seeking. Non-seekable backends keep normal playback.
    const bool resumed=command.start_ms && Mix_FadeInMusicPos(s.music,loops,fade,command.start_ms/1000.0)==0;
    if(!resumed)Check((fade>0?Mix_FadeInMusic(s.music,loops,fade):Mix_PlayMusic(s.music,loops))==0);
    s.music_member=command.member;
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
    s.clock.Start(command.loop,resumed?command.start_ms:0);
#endif
    if(command.start_ms)(*s.bindings.trace)<<"field music resume member="<<command.member
        <<" position_ms="<<command.start_ms<<" applied="<<resumed<<std::endl;
    const auto generation=s.bindings.music_generation();
    s.music_stream=std::make_unique<MusicStream>(s.music,operation,command.loop,command.on_script_finish,[&s,generation](std::uint64_t finished){s.bindings.music_finished(generation,finished);});
    s.music_last_tick=SDL_GetTicks();s.MusicPause();(*s.bindings.trace)<<"audio mixer music started operation="<<operation<<" member="<<command.member<<std::endl;
}
portable::MusicBookmark Audio::CaptureFieldMusic() const{
    auto& s=*impl_;
    if(!s.music_stream || s.music_paused || s.movie_muted)return {};
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
    if(!s.music_stream->Playing())return {};
    return {s.music_member,s.clock.Position(s.music_bytes)};
#else
    return {s.music_member,s.music_stream->LoopPositionMs()};
#endif
}
bool Audio::MusicPlaying() const{return impl_->music_stream&&impl_->music_stream->Playing();}
bool Audio::ApplyScriptMusicStop(std::uint64_t target_operation,std::uint32_t mode,float seconds,std::uint32_t threshold_bits){
    auto& s=*impl_;if(!s.music_stream||!s.music_stream->Owns(target_operation))return false;
    switch(mode){
        case 0u:if(seconds>0.1f)s.music_stream->FadeOut(seconds);else s.music_stream->StopImmediately();return true;
        case 1u:
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
            if(!s.music_stream->Playing() || !s.clock.Measure(s.music_bytes))return false;
            s.music_stream->UsePlaybackClock(s.clock);
#endif
            return s.music_stream->SetRemainingThreshold(threshold_bits);
        case 2u:return true;
        default:return false;
    }
}
void Audio::PauseMusic(bool paused){impl_->music_paused=paused;impl_->MusicPause();}
void Audio::StopSound(std::uint32_t handle){
    auto& s=*impl_;const auto i=s.samples.find(handle);if(i==s.samples.end())return;
    (*s.bindings.trace)<<"audio mixer sound stopped handle="<<handle<<" generation="<<i->second->generation<<std::endl;
    s.samples.erase(i);
}
void Audio::PauseSound(std::uint32_t handle,bool paused){
    auto& s=*impl_;const auto i=s.samples.find(handle);if(i==s.samples.end()||!s.Owns(*i->second,handle))return;
    const auto channel=i->second->channel;i->second->task_paused=paused;
    if(paused){if(!Mix_Paused(channel)){Mix_Pause(channel);(void)i->second->owner->Event(i->second->generation,handle,"paused");}}
    else if(!s.app_paused && Mix_Paused(channel)){Mix_Resume(channel);(void)i->second->owner->Event(i->second->generation,handle,"started");}
}
void Audio::PlaySound(const portable::SoundCommand& command){
    auto& s=*impl_;if(command.bytes.size()>INT_MAX || command.loops<0)throw std::runtime_error("invalid mixer sound parameters");
    StopSound(command.handle);auto sample=std::make_unique<Impl::Sample>();sample->generation=command.generation;sample->owner=s.bindings.sound_owner();
    if(!s.Owns(*sample,command.handle))return;
    auto* rw=SDL_RWFromConstMem(command.bytes.data(),static_cast<int>(command.bytes.size()));Check(rw!=nullptr);
    sample->chunk=Mix_LoadWAV_RW(rw,1);Check(sample->chunk!=nullptr);
    sample->dialogue=sample->owner->IsDialogueSample(command.handle);
    sample->RefreshVoice();
    Poll();int channel=-1;
    for(int i=0;i<32;++i){if(i!=portable::sceneAudioReservedChannel.load(std::memory_order_relaxed) && !Mix_Playing(i) && std::none_of(s.samples.begin(),s.samples.end(),[&](const auto& entry){return entry.second->channel==i;})){channel=i;break;}}
    if(channel<0)throw std::runtime_error("all mixer sound channels are owned");
    if(sample->dialogue)Check(Mix_RegisterEffect(channel,&Impl::Sample::Effect,nullptr,sample.get())!=0);
    sample->channel=channel;
    Check(Mix_PlayChannel(channel,sample->chunk,command.loops==0?-1:command.loops-1)>=0);
    if(!s.bindings.sound_owner()->Event(command.generation,command.handle,"prepared") || !s.bindings.sound_owner()->Event(command.generation,command.handle,"started"))throw std::logic_error("mixer sound start lost script owner");
    if(s.app_paused){Mix_Pause(sample->channel);s.bindings.sound_owner()->Event(command.generation,command.handle,"paused");}
    (*s.bindings.trace)<<"audio mixer sound started handle="<<command.handle<<" generation="<<command.generation<<" channel="<<sample->channel<<" member="<<command.member<<std::endl;
    s.samples.emplace(command.handle,std::move(sample));
}
void Audio::Poll(){
    auto& s=*impl_;const auto now=SDL_GetTicks();const float delta=s.music_last_tick?static_cast<float>(now-s.music_last_tick)*0.001f:0.0f;s.music_last_tick=now;
    if(s.music_stream && !s.movie_muted)s.music_stream->Update(delta);
    for(auto i=s.samples.begin();i!=s.samples.end();){
        if(!s.Owns(*i->second,i->first)){
            const bool same_owner=s.bindings.sound_owner()==i->second->owner && s.bindings.sound_generation()==i->second->generation;
            (*s.bindings.trace)<<"audio mixer sound retired handle="<<i->first<<" generation="<<i->second->generation
                <<" reason="<<(same_owner?"owner_terminal":"owner_changed")<<std::endl;
            i=s.samples.erase(i);continue;
        }
        if(Mix_Playing(i->second->channel)){i->second->RefreshVoice();++i;continue;}
        if(!i->second->owner->Event(i->second->generation,i->first,"completed"))throw std::logic_error("mixer sound completion lost script owner");
        (*s.bindings.trace)<<"audio mixer sound completed handle="<<i->first<<" generation="<<i->second->generation<<std::endl;i=s.samples.erase(i);
    }
}
void Audio::Pause(bool paused){
    auto& s=*impl_;if(s.app_paused==paused)return;s.app_paused=paused;s.MusicPause();
    for(auto i=s.samples.begin();i!=s.samples.end();){
        auto& [handle,sample]=*i;if(!s.Owns(*sample,handle)){i=s.samples.erase(i);continue;}
        if(sample->task_paused){++i;continue;}
        if(paused)Mix_Pause(sample->channel);else Mix_Resume(sample->channel);
        if(!sample->owner->Event(sample->generation,handle,paused?"paused":"started"))throw std::logic_error("mixer sound pause lost script owner");
        ++i;
    }
}
}
