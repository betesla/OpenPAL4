#include "music_stream.h"
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
#include "ports/switch/music_clock.h"
#endif

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::sdl_game {
namespace {
constexpr std::uint32_t kScriptFinishCallback = 1u;
}

MusicStream::MusicStream(Mix_Music* music,std::uint64_t operation,bool loop,
                         bool on_script_finish,Completion completion)
    :music_(music),operation_(operation),
     stream_token_(static_cast<std::uint32_t>(operation^(operation>>32u))),
     loop_(loop),completion_(std::move(completion)){
    if(!music_||!operation_)throw std::invalid_argument("invalid SDL music owner");
    if(!stream_token_)stream_token_=1u;
    (void)pal4::AudioStream::Initialize(state_,static_cast<std::uint32_t>(operation_),
        on_script_finish?kScriptFinishCallback:0u,*this);
    state_.stream=stream_token_;state_.active=1u;
}

MusicStream::~MusicStream(){RestoreFadeVolume();}
void MusicStream::RestoreFadeVolume() noexcept {
    // SDL_mixer has one volume for all music, not one per PAL4 stream.
    // Do not undo a newer settings change or the movie player's mute.
    if(volume_before_fade_>=0 && Mix_VolumeMusic(-1)==last_fade_volume_)
        Mix_VolumeMusic(volume_before_fade_);
    volume_before_fade_=last_fade_volume_=-1;
}
bool MusicStream::Owns(std::uint64_t operation)const{return operation_==operation;}
bool MusicStream::Playing()const{return state_.stream!=0u&&Mix_PlayingMusic()!=0;}
std::uint64_t MusicStream::Operation()const{return operation_;}
std::uint32_t MusicStream::LoopPositionMs()const{
    std::uint32_t total{},current{};
    return loop_ && Playing() && ReadMilliseconds(total,current) ? current : 0;
}
bool MusicStream::SetRemainingThreshold(std::uint32_t bits){
    std::uint32_t total{},current{};
    if(!ReadMilliseconds(total,current))return false;
    state_.remaining_threshold_bits=bits;
    return true;
}
void MusicStream::FadeOut(float seconds){(void)pal4::AudioStream::FadeOut(state_,seconds,*this);}
void MusicStream::StopImmediately(){(void)pal4::AudioStream::Release(state_,*this);}
void MusicStream::Update(float seconds){
    if(state_.active==1u){
        std::uint32_t total{},current{};
        if(!ReadMilliseconds(total,current)){
            if(StreamStatus(stream_token_)==8u)
                (void)pal4::AudioStream::Release(state_,*this);
            return;
        }
        sampled_total_ms_=total;sampled_current_ms_=current;
        position_sample_ready_=true;
        (void)pal4::AudioStream::Update(state_,seconds,*this);
        position_sample_ready_=false;
        return;
    }
    // Fade-in/out and end-of-stream handling do not need transport position.
    (void)pal4::AudioStream::Update(state_,seconds,*this);
}

void MusicStream::InitializePath(pal4::AudioStreamState&){}
std::uint32_t MusicStream::CleanupPath(pal4::AudioStreamState&){return 0u;}
void MusicStream::CloseMilesStream(std::uint32_t stream){
    if(stream!=stream_token_)throw std::logic_error("SDL music stream owner mismatch");
    Mix_HaltMusic();
    RestoreFadeVolume();
}
std::uint32_t MusicStream::InvokeCallback(std::uint32_t callback,std::uint32_t parent){
    if(callback!=kScriptFinishCallback||parent!=static_cast<std::uint32_t>(operation_))
        throw std::logic_error("SDL music completion callback owner mismatch");
    if(completion_)completion_(operation_);
    return 0u;
}
std::uint32_t MusicStream::CloseTempFile(std::uint32_t){return 0u;}
std::uint32_t MusicStream::StreamStatus(std::uint32_t stream){
    if(stream!=stream_token_)throw std::logic_error("SDL music status owner mismatch");
    return Mix_PlayingMusic()!=0?1u:8u;
}
void MusicStream::StreamMilliseconds(std::uint32_t stream,std::uint32_t& total,std::uint32_t& current){
    if(stream!=stream_token_)throw std::logic_error("SDL music position owner mismatch");
    if(!position_sample_ready_)
        throw std::logic_error("SDL music position sample was not validated");
    total=sampled_total_ms_;current=sampled_current_ms_;
    position_sample_ready_=false;
}
bool MusicStream::ReadMilliseconds(std::uint32_t& total,std::uint32_t& current)const{
#if SDL_MIXER_VERSION_ATLEAST(2,6,0)
    if(Mix_PlayingMusic()==0)return false;
    const double duration=Mix_MusicDuration(music_),raw_position=Mix_GetMusicPosition(music_);
    if(!std::isfinite(duration)||!std::isfinite(raw_position)||duration<=0.0||raw_position<0.0)return false;
    const double position=loop_&&duration>0.0?std::fmod(raw_position,duration):raw_position;
    const auto to_ms=[](double seconds){const double ms=seconds*1000.0;return ms>=4294967295.0?0xffffffffu:static_cast<std::uint32_t>(ms);};
    total=to_ms(duration);current=to_ms(position);
    return true;
#elif defined(__SWITCH__)
    return clock_ && Playing() && clock_->Read(total,current);
#else
    (void)music_;(void)total;(void)current;
    return false;
#endif
}
float MusicStream::MasterVolume(){return static_cast<float>(Mix_VolumeMusic(-1))/static_cast<float>(MIX_MAX_VOLUME);}
std::uint32_t MusicStream::SetStreamVolume(std::uint32_t stream,std::uint32_t left_bits,std::uint32_t right_bits){
    if(stream!=stream_token_)throw std::logic_error("SDL music volume owner mismatch");
    const float left=std::bit_cast<float>(left_bits),right=std::bit_cast<float>(right_bits);
    if(!std::isfinite(left)||!std::isfinite(right))return 0u;
    const float level=std::clamp((left+right)*0.5f,0.0f,1.0f);
    const int next=static_cast<int>(level*MIX_MAX_VOLUME);
    const int previous=Mix_VolumeMusic(next);
    if(previous!=last_fade_volume_)volume_before_fade_=previous;
    last_fade_volume_=next;
    return 0u;
}
void MusicStream::ReadStreamVolume(std::uint32_t stream,std::uint32_t& left_bits,std::uint32_t& right_bits){
    if(stream!=stream_token_)throw std::logic_error("SDL music volume owner mismatch");
    const float level=MasterVolume();left_bits=right_bits=std::bit_cast<std::uint32_t>(level);
}
} // namespace pal4::sdl_game
