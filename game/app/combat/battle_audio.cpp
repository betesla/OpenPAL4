#include "battle_audio.h"
#include "media/audio/openal_combat_listener.h"
#include "media/audio/openal_sound_3d.h"
#include "media/audio/sound_3d.h"
#include "media/audio/sound_asset.h"
#ifdef PAL4_COMBAT_SDL_MIXER_LOOPBACK
#include "media/audio/openal_mixer_bridge.h"
#endif
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
struct ChapterCombatAudio::Impl final {
    std::filesystem::path game_data;
    portable::Sound3dServices spatial;
#ifdef PAL4_COMBAT_SDL_MIXER_LOOPBACK
    portable::OpenAlLoopbackFormat format;
#endif
    portable::OpenAlSound3d device;
    portable::OpenAlCombatListener listener;
#ifdef PAL4_COMBAT_SDL_MIXER_LOOPBACK
    OpenAlMixerBridge bridge;
#endif
    Impl(std::filesystem::path path,std::uint64_t generation,portable::OpenAlDistanceModel model)
        :game_data(std::move(path)),spatial(generation,[this](auto name){return portable::ReadOriginalSound(game_data,name);}),
#ifdef PAL4_COMBAT_SDL_MIXER_LOOPBACK
         format(OpenAlMixerBridge::MixerFormat()),
         device(model,[this](auto g,auto handle,auto event){(void)spatial.Event(g,handle,event);},format),listener(device),
         bridge(format,[](void* owner,std::int16_t* output,int frames) noexcept{
             static_cast<portable::OpenAlSound3d*>(owner)->RenderLoopback(output,frames);
         },&device){
#else
         device(model,
            [this](auto g,auto handle,auto event){(void)spatial.Event(g,handle,event);}),listener(device){
#endif
        if(game_data.empty() || !generation)throw std::invalid_argument("Combat audio requires game data and generation");
    }
};
ChapterCombatAudio::ChapterCombatAudio(const std::filesystem::path& path,std::uint64_t generation,portable::OpenAlDistanceModel model)
    :impl_(std::make_unique<Impl>(path,generation,model)){}
ChapterCombatAudio::~ChapterCombatAudio()=default;
portable::OpenAlCombatListener& ChapterCombatAudio::Listener()noexcept{return impl_->listener;}
portable::Sound3dServices& ChapterCombatAudio::Spatial()noexcept{return impl_->spatial;}
void ChapterCombatAudio::Pump(){while(auto command=impl_->spatial.TakeCommand())impl_->device.Execute(*command);impl_->device.Poll();}
void ChapterCombatAudio::Pause(bool paused) noexcept{
#ifdef PAL4_COMBAT_SDL_MIXER_LOOPBACK
    impl_->bridge.Pause(paused);
#else
    (void)paused;
#endif
}
}
