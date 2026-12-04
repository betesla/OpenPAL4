#include "media/audio/openal_mixer_bridge.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <stdexcept>
#include <vector>

using pal4::sdl_game::OpenAlMixerBridge;
namespace {
void Check(bool ok){if(!ok)throw std::runtime_error("SDL mixer loopback bridge contract failed");}
struct Renderer {std::atomic<unsigned> calls{};int channels{};};
void Render(void* owner,std::int16_t* output,int frames) noexcept{
    auto& renderer=*static_cast<Renderer*>(owner);++renderer.calls;
    std::fill_n(output,frames*renderer.channels,static_cast<std::int16_t>(20000));
}
}
int main(){
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
    Check(SDL_Init(SDL_INIT_AUDIO)==0);
    Check(Mix_OpenAudio(48000,AUDIO_S16SYS,2,256)==0);
    const auto format=OpenAlMixerBridge::MixerFormat();Renderer renderer;renderer.channels=format.channels;
    {
        OpenAlMixerBridge bridge(format,Render,&renderer);
        bool rejected=false;try{OpenAlMixerBridge other(format,Render,&renderer);}catch(const std::logic_error&){rejected=true;}
        Check(rejected); // A second Scene/Combat owner must not replace postmix.
        // Detach before exercising the same mixing path directly, so the
        // dummy audio thread cannot concurrently use the scratch buffer.
        Mix_SetPostMix(nullptr,nullptr);
        std::vector<std::int16_t> music(4096*format.channels,20000);
        bridge.Mix(reinterpret_cast<unsigned char*>(music.data()),static_cast<int>(music.size()*sizeof(music[0])));
        Check(std::all_of(music.begin(),music.end(),[](auto value){return value==32767;}));
        bridge.Pause(true);
        const auto paused=renderer.calls.load();
        std::fill(music.begin(),music.end(),10000);
        bridge.Mix(reinterpret_cast<unsigned char*>(music.data()),static_cast<int>(music.size()*sizeof(music[0])));
        Check(renderer.calls.load()==paused);
        Check(std::all_of(music.begin(),music.end(),[](auto value){return value==10000;}));
    }
    {
        OpenAlMixerBridge bridge(format,Render,&renderer);
        const auto initial=renderer.calls.load();
        for(int i=0;i<100 && renderer.calls.load()==initial;++i)SDL_Delay(5);
        Check(renderer.calls.load()>initial);
        bridge.Pause(true);
        SDL_Delay(30);const auto paused=renderer.calls.load();SDL_Delay(30);Check(renderer.calls.load()==paused);
        bridge.Pause(false);
        for(int i=0;i<100 && renderer.calls.load()==paused;++i)SDL_Delay(5);
        Check(renderer.calls.load()>paused);
    }
    const auto stopped=renderer.calls.load();SDL_Delay(30);Check(renderer.calls.load()==stopped);
    Mix_CloseAudio();SDL_Quit();
}
