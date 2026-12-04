#include "media/audio/sound_3d.h"
#include <stdexcept>
#include <vector>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::vector<std::uint8_t> Wave(){return {'R','I','F','F',38,0,0,0,'W','A','V','E',
    'f','m','t',' ',16,0,0,0,1,0,1,0,0x40,0x1f,0,0,0x40,0x1f,0,0,1,0,8,0,
    'd','a','t','a',2,0,0,0,0,0};}
}
int main(){
    Sound3dServices sound(9,[](std::string_view path){Check(path=="gamedata\\PALSound\\wind.wav","asset path");return Wave();});
    const auto handle=sound.Play("gamedata\\PALSound\\wind.wav",{1,2,3},0,100,25);
    Check(handle && sound.Exists(handle) && sound.IsPlaying(handle),"new voice");
    auto command=sound.TakeCommand();
    Check(command && command->kind==Sound3dCommandKind::play && command->handle==handle && command->generation==9 &&
          command->member=="wind.wav" && command->loops==0 && command->position[2]==3 &&
          command->max_distance==100 && command->min_distance==25 && command->bytes==Wave(),"play command");
    Check(sound.Suspend(handle) && !sound.IsPlaying(handle) && sound.Exists(handle),"suspend");
    Check(sound.Resume(handle) && sound.IsPlaying(handle),"resume");
    Check(sound.SetPosition(handle,{4,5,6}),"position");
    for(auto kind:{Sound3dCommandKind::suspend,Sound3dCommandKind::resume,Sound3dCommandKind::position}){
        command=sound.TakeCommand();Check(command && command->kind==kind && command->handle==handle,"ordered same-handle commands");
    }
    Check(command->position[0]==4 && command->position[2]==6,"position data");
    Check(!sound.Event(8,handle,"completed") && sound.Exists(handle),"stale generation");
    Check(sound.Event(9,handle,"completed") && !sound.Exists(handle),"completion");
    const auto second=sound.Play("gamedata\\PALSound\\wind.wav",{0,0,0},1,2,1);
    (void)sound.TakeCommand();Check(second!=handle && sound.Stop(second) && !sound.Exists(second),"stop");
    command=sound.TakeCommand();Check(command && command->kind==Sound3dCommandKind::stop && command->handle==second,"stop command");
    bool rejected=false;try{(void)sound.Play("gamedata\\PALSound\\..\\bad.wav",{0,0,0},1,2,1);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected && !sound.TakeCommand(),"invalid asset accepted");
    Sound3dServices floor(10,[](std::string_view path){Check(path=="gamedata\\palSound\\WF021.WAV","original floor sound spelling changed");return Wave();});
    const auto landing=floor.Play("gamedata\\palSound\\WF021.WAV",{1,2,3},1,600,300);
    command=floor.TakeCommand();Check(landing && command && command->member=="WF021.WAV" && command->loops==1 && command->max_distance==600 && command->min_distance==300,"original floor landing sound");
    rejected=false;try{(void)floor.Play("gamedata\\palSound\\..\\bad.wav",{0,0,0},1,600,300);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected && !floor.TakeCommand(),"mixed case traversal accepted");
}
