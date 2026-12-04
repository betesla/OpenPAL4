#pragma once
#include "media/audio/openal_sound_3d.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace pal4::sdl_game {
// The mixer and renderer must outlive this single postmix owner.
class OpenAlMixerBridge final {
public:
    using Render=void (*)(void*,std::int16_t*,int) noexcept;
    static portable::OpenAlLoopbackFormat MixerFormat();
    OpenAlMixerBridge(portable::OpenAlLoopbackFormat,Render,void*);
    ~OpenAlMixerBridge();
    OpenAlMixerBridge(const OpenAlMixerBridge&)=delete;
    OpenAlMixerBridge& operator=(const OpenAlMixerBridge&)=delete;
    void Mix(unsigned char* stream,int length) noexcept;
    void Pause(bool paused) noexcept { paused_.store(paused,std::memory_order_release); }
private:
    static void Callback(void*,unsigned char*,int) noexcept;
    portable::OpenAlLoopbackFormat format_;
    Render render_;
    void* owner_;
    std::atomic<bool> paused_{};
    std::array<std::int16_t,2048> buffer_{};
};
}
