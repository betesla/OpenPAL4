#include "../../app/sdl/jump_audio.h"
#include "../../app/combat/battle_audio.h"
#include "media/audio/openal_sound_3d.h"
#include <stdexcept>
#include <iostream>
using namespace pal4::portable;using namespace pal4::sdl_game;
int main(int argc,char** argv)try{
 if(argc!=2)throw std::invalid_argument("usage: chapter-jump-audio-contract ORIGINAL-gamedata");
 ChapterJumpAudio binding;
 {ChapterJumpAudioOwner owner(binding,argv[1],1,OpenAlDistanceModel::inverse_clamped);
  if(!binding.listener||!binding.spatial_sample)throw std::logic_error("jump callbacks not bound");
  binding.listener({10,20,-30});binding.spatial_sample("gamedata\\palSound\\WF021.wav",{11,20,30},1,600,300);owner.Pump();
  bool rejected=false;try{ChapterJumpAudioOwner duplicate(binding,argv[1],2,OpenAlDistanceModel::inverse_clamped);}catch(const std::logic_error&){rejected=true;}if(!rejected)throw std::logic_error("duplicate jump binding");
  owner.Pause(true);owner.Pause(false);owner.Close();if(binding.listener||binding.spatial_sample)throw std::logic_error("retired jump callbacks");}
 {ChapterJumpAudioOwner next(binding,argv[1],3,OpenAlDistanceModel::inverse_clamped);next.Close();}
 {ChapterCombatAudio audio(argv[1],4,OpenAlDistanceModel::inverse_clamped);
  {ChapterJumpAudioBinding lease(binding,audio);binding.listener({1,2,-3});binding.spatial_sample("gamedata\\PALSound\\WA14.wav",{1,2,3},1,600,300);audio.Pump();}
  if(binding.listener||binding.spatial_sample)throw std::logic_error("borrowed audio callbacks survived lease");
  {ChapterJumpAudioBinding again(binding,audio);again.Close();}}
 std::cout<<"jump spatial actual sound binding, pump and handoff passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
