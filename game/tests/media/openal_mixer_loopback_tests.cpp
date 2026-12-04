#include "media/audio/openal_mixer_bridge.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <algorithm>
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace pal4::portable;
using pal4::sdl_game::OpenAlMixerBridge;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Word(std::vector<std::uint8_t>& bytes,unsigned value,unsigned count){
    for(unsigned i=0;i<count;++i)bytes.push_back(static_cast<std::uint8_t>(value>>(8*i)));
}
std::vector<std::uint8_t> Wave(){
    constexpr unsigned samples=4800;
    std::vector<std::uint8_t> bytes{'R','I','F','F'};Word(bytes,36+samples*2,4);
    for(char c:std::string("WAVEfmt "))bytes.push_back(static_cast<std::uint8_t>(c));
    Word(bytes,16,4);Word(bytes,1,2);Word(bytes,1,2);Word(bytes,48000,4);
    Word(bytes,96000,4);Word(bytes,2,2);Word(bytes,16,2);
    for(char c:std::string("data"))bytes.push_back(static_cast<std::uint8_t>(c));
    Word(bytes,samples*2,4);
    for(unsigned i=0;i<samples;++i)Word(bytes,static_cast<std::uint16_t>(i%48<24?12000:-12000),2);
    return bytes;
}
struct RenderState {
    OpenAlSound3d& device;int channels;
    std::atomic<unsigned> calls{},nonzero{};
    static void Render(void* owner,std::int16_t* output,int frames) noexcept {
        auto& state=*static_cast<RenderState*>(owner);
        state.device.RenderLoopback(output,frames);
        ++state.calls;
        if(std::any_of(output,output+frames*state.channels,[](auto sample){return sample!=0;}))++state.nonzero;
    }
};
}
int main() try {
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
    Check(SDL_Init(SDL_INIT_AUDIO)==0,"SDL audio init");
    Check(Mix_OpenAudio(48000,AUDIO_S16SYS,2,256)==0,"SDL mixer device");
    const auto format=OpenAlMixerBridge::MixerFormat();
    std::vector<std::int16_t> music(4800*2,1000);
    auto* chunk=Mix_QuickLoad_RAW(reinterpret_cast<Uint8*>(music.data()),static_cast<Uint32>(music.size()*2));
    Check(chunk!=nullptr,"music PCM chunk");
    const int channel=Mix_PlayChannel(-1,chunk,-1);Check(channel>=0,"music channel");
    unsigned completed{};
    {
        OpenAlSound3d device(OpenAlDistanceModel::none,[&](auto generation,auto handle,std::string_view event){
            Check(generation==1 && handle==7,"foreign loopback completion");
            if(event=="completed")++completed;
        },format);
        device.SetListener({0,0,0},{0,0,-1},{0,1,0});
        RenderState state{device,format.channels};
        {
            OpenAlMixerBridge bridge(format,&RenderState::Render,&state);
            bridge.Pause(true);SDL_Delay(20);
            Sound3dCommand command;command.kind=Sound3dCommandKind::play;
            command.generation=1;command.handle=7;command.loops=1;
            command.min_distance=1;command.max_distance=100;command.position={0,0,-1};command.bytes=Wave();
            device.Execute(command);
            const auto paused=state.calls.load();SDL_Delay(40);device.Poll();
            Check(state.calls.load()==paused && completed==0,"paused OpenAL advanced");
            Check(Mix_Playing(channel)!=0,"music stopped while spatial audio paused");
            bridge.Pause(false);
            for(unsigned i=0;i<400 && !completed;++i){SDL_Delay(5);device.Poll();}
            Check(completed==1 && state.nonzero.load()>0,"real OpenAL callback-buffer PCM/completion missing");
            Check(Mix_Playing(channel)!=0,"music did not coexist with spatial output");
        }
        const auto stopped=state.calls.load();SDL_Delay(30);
        Check(state.calls.load()==stopped,"postmix retained destroyed bridge");
        Check(Mix_Playing(channel)!=0,"bridge shutdown closed the mixer device");
    }
    Mix_HaltChannel(channel);Mix_FreeChunk(chunk);Mix_CloseAudio();SDL_Quit();
    std::cout<<"real OpenAL loopback PCM, music coexistence, pause/resume, natural completion and detach passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
