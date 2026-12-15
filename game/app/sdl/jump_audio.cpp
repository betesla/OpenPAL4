#include "jump_audio.h"
#include "../combat/battle_audio.h"
#include "media/audio/openal_combat_listener.h"
#include "media/audio/sound_3d.h"
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
ChapterJumpAudioBinding::ChapterJumpAudioBinding(portable::ChapterJumpAudio& target,ChapterCombatAudio& audio){
    if(target.listener||target.spatial_sample)throw std::logic_error("jump audio already bound");
    target.listener=[&audio](portable::Point3 point){audio.Listener().SetPosition(point);};
    try{
        target.spatial_sample=[&audio](std::string_view path,portable::Point3 point,std::uint32_t count,float maximum,float minimum){(void)audio.Spatial().Play(path,point,count,maximum,minimum);};
        target_=&target;
    }catch(...){target.listener={};throw;}
}
ChapterJumpAudioBinding::~ChapterJumpAudioBinding(){Close();}
void ChapterJumpAudioBinding::Close()noexcept{if(target_){target_->listener={};target_->spatial_sample={};target_=nullptr;}}
struct ChapterJumpAudioOwner::Impl {
    portable::ChapterJumpAudio& target;ChapterCombatAudio audio;ChapterJumpAudioBinding binding;
    static portable::ChapterJumpAudio& CheckTarget(portable::ChapterJumpAudio& target){
        if(target.listener||target.spatial_sample)throw std::logic_error("jump audio already bound");
        return target;
    }
    Impl(portable::ChapterJumpAudio& output,portable::SoundReader reader,std::uint64_t generation,portable::OpenAlDistanceModel model)
        :target(CheckTarget(output)),audio(std::move(reader),generation,model),binding(target,audio){}
};
ChapterJumpAudioOwner::ChapterJumpAudioOwner(portable::ChapterJumpAudio& target,portable::SoundReader reader,std::uint64_t generation,portable::OpenAlDistanceModel model)
    :impl_(std::make_unique<Impl>(target,std::move(reader),generation,model)){}
ChapterJumpAudioOwner::~ChapterJumpAudioOwner()=default;
void ChapterJumpAudioOwner::Pump(){if(!impl_)throw std::logic_error("jump audio retired");impl_->audio.Pump();}
void ChapterJumpAudioOwner::Pause(bool value)noexcept{if(impl_)impl_->audio.Pause(value);}
void ChapterJumpAudioOwner::Close()noexcept{impl_.reset();}
}
