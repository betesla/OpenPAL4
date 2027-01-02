#pragma once
#include <SDL.h>
#include <mpg123.h>
#include <cstdint>
#include <algorithm>
#include <limits>
#include <memory>
#include <span>

namespace pal4::sdl_game {
// devkitPro SDL_mixer 2.0.4 supports starting at a position but has no
// position query. Count unpaused playback and wrap it at the MP3 duration.
// Inspect the in-memory file on demand (encounter bookmark or script
// remaining-time threshold), at most once per playback, never per frame.
class SwitchMusicClock {
    std::uint32_t since_{},elapsed_{};
    bool loop_{},paused_{};
    std::uint32_t duration_{};
    bool measured_{};
public:
    void Start(bool loop,std::uint32_t offset){
        since_=SDL_GetTicks();elapsed_=offset;loop_=loop;paused_=false;
        duration_=0;measured_=false;
    }
    void Pause(bool pause){
        if(pause==paused_)return;
        const auto now=SDL_GetTicks();
        if(pause)elapsed_+=now-since_;
        else since_=now;
        paused_=pause;
    }
    bool Measure(std::span<const std::uint8_t> bytes){
        if(!measured_){duration_=Scan(bytes);measured_=true;}
        return duration_!=0;
    }
    bool Read(std::uint32_t& total,std::uint32_t& current) const {
        if(!duration_)return false;
        const auto elapsed=elapsed_+(paused_?0u:SDL_GetTicks()-since_);
        total=duration_;
        current=loop_?elapsed%duration_:std::min(elapsed,duration_);
        return true;
    }
    std::uint32_t Position(std::span<const std::uint8_t> bytes){
        std::uint32_t total{},current{};
        return loop_ && Measure(bytes) && Read(total,current)?current:0;
    }
private:
    static std::uint32_t Scan(std::span<const std::uint8_t> bytes){
        if(bytes.empty() || bytes.size()>std::numeric_limits<int>::max())return 0;
        // SDL_mixer already initialized mpg123. Use a separate reader so
        // scanning never moves the live decoder or its SDL_RWops cursor.
        std::unique_ptr<SDL_RWops,decltype(&SDL_FreeRW)> rw(
            SDL_RWFromConstMem(bytes.data(),static_cast<int>(bytes.size())),SDL_FreeRW);
        std::unique_ptr<mpg123_handle,decltype(&mpg123_delete)> decoder(mpg123_new(nullptr,nullptr),mpg123_delete);
        if(!rw || !decoder)return 0;
        auto read=[](void* io,void* dst,size_t len)->mpg123_ssize_t{
            return SDL_RWread(static_cast<SDL_RWops*>(io),dst,1,len);
        };
        auto seek=[](void* io,off_t pos,int origin)->off_t{
            return SDL_RWseek(static_cast<SDL_RWops*>(io),pos,origin);
        };
        auto* mp=decoder.get();
        long rate{};int channels{},encoding{};
        if(mpg123_replace_reader_handle(mp,read,seek,nullptr)!=MPG123_OK ||
           mpg123_open_handle(mp,rw.get())!=MPG123_OK ||
           mpg123_getformat(mp,&rate,&channels,&encoding)!=MPG123_OK || rate<=0 ||
           mpg123_scan(mp)!=MPG123_OK)return 0;
        const auto samples=mpg123_length(mp);
        if(samples<=0)return 0;
        const auto duration=static_cast<std::uint64_t>(samples)*1000/rate;
        return duration<=std::numeric_limits<std::uint32_t>::max()?static_cast<std::uint32_t>(duration):0;
    }
};
}
