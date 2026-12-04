#include "media/audio/openal_sound_3d.h"
#include "../../media/audio/openal_pcm_repeat.h"
#include <stdexcept>
#include <chrono>
#include <thread>
#include <vector>

using namespace pal4::portable;
namespace {
void Check(bool ok){if(!ok)throw std::runtime_error("OpenAL sound contract failed");}
std::vector<std::uint8_t> Wave(){return {'R','I','F','F',38,0,0,0,'W','A','V','E',
    'f','m','t',' ',16,0,0,0,1,0,1,0,0x40,0x1f,0,0,0x40,0x1f,0,0,1,0,8,0,
    'd','a','t','a',2,0,0,0,128,128};}
}
int main(){
    const std::vector<std::uint8_t> sample{1,2,3,4,5,6};
    detail::PcmRepeat repeat(sample,3,2);std::array<std::uint8_t,20> output{};
    Check(repeat.Read(output.data(),4)==4);
    // No reads occur while paused; resuming continues at the prior cursor.
    Check(repeat.Read(output.data()+4,16)==14);
    for(std::size_t i=0;i<18;++i)Check(output[i]==sample[i%sample.size()]);
    Check(repeat.Read(output.data(),2)==0);
    unsigned completed{};OpenAlSound3d backend(OpenAlDistanceModel::inverse_clamped,[&](auto,auto,std::string_view event){if(event=="completed")++completed;});
    backend.SetListener({0,0,0},{0,0,-1},{0,1,0});
    Sound3dCommand command;command.kind=Sound3dCommandKind::play;command.generation=3;command.handle=7;command.loops=0;
    command.position={1,2,3};command.min_distance=10;command.max_distance=100;command.bytes=Wave();backend.Execute(command);
    command.kind=Sound3dCommandKind::suspend;backend.Execute(command);backend.Poll();Check(completed==0);
    command.kind=Sound3dCommandKind::position;command.position={2,3,4};backend.Execute(command);
    command.kind=Sound3dCommandKind::resume;backend.Execute(command);backend.Poll();Check(completed==0);
    command.kind=Sound3dCommandKind::stop;backend.Execute(command);backend.Poll();Check(completed==0);
    command.kind=Sound3dCommandKind::play;command.loops=2;backend.Execute(command);
    for(unsigned i=0;i<200 && !completed;++i){std::this_thread::sleep_for(std::chrono::milliseconds(5));backend.Poll();}
    Check(completed==1);
    command.kind=Sound3dCommandKind::play;command.bytes=Wave();command.bytes[22]=2;bool rejected=false;
    try{backend.Execute(command);}catch(const std::runtime_error&){rejected=true;}Check(rejected);
}
