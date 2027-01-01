// Run with SDL_AUDIODRIVER=dummy and a user-supplied >= 3s MP3 or non-music effect.
#include "media/audio/scene_audio.h"
#include "media/audio/scene_audio_channel.h"
#include "media/audio/dialogue_gain.h"
#include "core/resources/mounted_resource.h"
#include <array>
#include <atomic>
#include <SDL.h>
#include <SDL_mixer.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstring>
#include <stdexcept>
using namespace pal4::portable;
struct MemoryMount final:ResourceMount {
    std::vector<std::uint8_t> data;
    bool lookup(const char* path,std::uint64_t& size) const override {if(std::string_view(path)!="scene-audio/local.test/voice.mp3")return false;size=data.size();return true;}
    void read(const char*,std::uint64_t pos,std::span<std::uint8_t> out) const override {std::memcpy(out.data(),data.data()+pos,out.size());}
};
void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
// Two independent, constant PCM probes in a dummy device. Observe the
// actual postmix samples, not a UI value or the inputs to the effect.
void buses(){
    struct Probe {
        std::atomic<unsigned> gain{100};
        std::atomic<int> left{-1},right{-1};
    } probe;
    std::array<std::int16_t,4096> dialogue{},ambient{};
    for(std::size_t i=0;i<dialogue.size();i+=2){
        dialogue[i]=12000;ambient[i+1]=1860;
    }
    auto* voice=Mix_QuickLoad_RAW(reinterpret_cast<Uint8*>(dialogue.data()),sizeof(dialogue));
    auto* other=Mix_QuickLoad_RAW(reinterpret_cast<Uint8*>(ambient.data()),sizeof(ambient));
    require(voice && other,"PCM probes");
    Mix_SetPostMix([](void* data,Uint8* pcm,int n){
        if(n<4)return;
        auto* probe=static_cast<Probe*>(data);
        std::int16_t samples[2];std::memcpy(samples,pcm,sizeof(samples));
        probe->left=samples[0];probe->right=samples[1];
    },&probe);
    require(Mix_RegisterEffect(0,[](int,void* p,int n,void* user){
        ApplyDialogueGain(p,std::size_t(n),static_cast<Probe*>(user)->gain.load());
    },nullptr,&probe)!=0,"register gain");
    require(Mix_PlayChannel(0,voice,-1)==0 && Mix_PlayChannel(1,other,-1)==1,"play PCM probes");
    const auto expect=[&](int left){
        for(int i=0;i<100 && (probe.left!=left || probe.right!=1860);++i)SDL_Delay(5);
        const bool ok=probe.left==left && probe.right==1860;
        if(!ok)std::cerr<<"postmix expected "<<left<<"/1860 observed "<<probe.left<<"/"<<probe.right<<'\n';
        return ok;
    };
    bool ok=expect(12000);
    probe.gain=200;ok=expect(24000) && ok;
    probe.gain=300;ok=expect(32767) && ok;
    Mix_VolumeChunk(voice,0);ok=expect(0) && ok;
    Mix_HaltChannel(0);Mix_HaltChannel(1);Mix_SetPostMix(nullptr,nullptr);
    Mix_FreeChunk(voice);Mix_FreeChunk(other);
    require(ok,"bus changed or clipping/mute failed");
    std::cout<<"PASS postmix dialogue 12000/24000/32767/0, independent channel 1860\n";
}
int main(int argc,char** argv){
    try{
        require(argc==2,"supply user-provided MP3");std::ifstream f(argv[1],std::ios::binary);require(bool(f),"cannot open MP3");
        auto mount=std::make_shared<MemoryMount>();mount->data.assign(std::istreambuf_iterator<char>(f),{});gameResources.publish(mount);
        require(SDL_Init(SDL_INIT_AUDIO)==0,"SDL init");require((Mix_Init(MIX_INIT_MP3)&MIX_INIT_MP3)!=0,"MP3 decoder");
        require(Mix_OpenAudio(48000,AUDIO_S16SYS,2,512)==0,"audio open");Mix_AllocateChannels(32);
        buses();
        {
            Mix_Volume(-1,67);
            SceneAudio scene;require(scene.start("scene-audio/local.test/voice.mp3"),"start");SDL_Delay(300);
            auto a=scene.milliseconds();require(a && *a>0,"no mixer frames");
            const int channel=sceneAudioReservedChannel.load();require(channel>=0,"no scene channel");
            require(!scene.gain(101),"out-of-range gain accepted");
            require(scene.gain(0) && Mix_Volume(channel,-1)==0,"scene mute");
            const auto beforeMute=scene.milliseconds();SDL_Delay(100);
            require(beforeMute && scene.milliseconds() && *scene.milliseconds()>*beforeMute,"mute stopped clock");
            require(scene.gain(85) && Mix_Volume(channel,-1)==109,"scene 85 percent");
            require(scene.pause(true),"pause");SDL_Delay(100);auto b=scene.milliseconds();SDL_Delay(100);require(scene.milliseconds()==b,"pause advanced");
            require(scene.seek(1000),"paused seek");require(scene.milliseconds() && *scene.milliseconds()==1000,"seek position");
            SceneAudioFocus(false);require(scene.pause(false),"manual resume while unfocused");SDL_Delay(100);require(scene.milliseconds() && *scene.milliseconds()==1000,"focus pause lost");
            SceneAudioFocus(true);SDL_Delay(200);require(scene.milliseconds() && *scene.milliseconds()>1000,"resume did not advance");
            scene.stop();require(!scene.milliseconds(),"cancel retained clock");
            require(Mix_Volume(channel,-1)==67,"scene channel gain was not restored");
        }
        Mix_CloseAudio();Mix_Quit();SDL_Quit();std::cout<<"PASS real SDL mixer frames, pause, seek, focus and stop\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
