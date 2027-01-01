#include "core/extensions/presentation/presentation.h"
#include "core/extensions/presentation/playback.h"
#include "core/extensions/presentation/view.h"
#include "app/sdl/frame_step_plan.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace pal4::presentation;
namespace {
using C=Context;
using G=Gesture;
void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
template<class F> void Reject(F f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("expected failure");
}
bool Only(const Dispatch& d,std::string_view action,Phase phase=Phase::trigger){
    return d.actions.size()==1 && d.actions.front().action==action && d.actions.front().phase==phase;
}
void OfficialAndReplacement(std::string_view text,const Profile& extension){
    using pal4::sdl_game::PlanFrameSteps;
    Services official(ReadProfile(text,"pal4.base"));
    const auto reference=PlanFrameSteps(2.f,false,false);
    Check(reference.count==3 && reference.seconds==.15f/3,"platform baseline");
    ClockLease primary(official.Settings().clock);
    const auto checkDefault=[&]{
        const auto normal=PlanFrameSteps(2.f,false,false);
        const auto fixed=PlanFrameSteps(.5f,true,false);
        const auto fast=PlanFrameSteps(.1f,false,true);
        Check(normal.count==reference.count && normal.seconds==reference.seconds &&
              fixed.count==1 && fixed.seconds==.017f && fast.count==10 && fast.seconds==.05f,"clock baseline");
        Check(official.Settings().owner=="pal4.base" && official.DialogueGain()==1 &&
              official.TextRate()==1 && official.Advance(.01).combat==.01,"presentation baseline");
        Check(!official.Input(C::scene,"F8",true,0).consumed &&
              !official.Input(C::dialogue,"Escape",true,1).consumed,"native device ownership");
        const auto movie=official.Input(C::movie,"Escape",true,2);
        Check(movie.consumed && Only(movie,"skipMovie") && movie.actions.front().owner=="pal4.base",
              "official movie owner");
        official.Input(C::movie,"Escape",false,3);
        float yaw=-8,pitch=5;int wheel=-2;
        official.Camera(C::scene,yaw,pitch,wheel);
        Check(yaw==-8 && pitch==5 && wheel==-2,"camera baseline");
        official.Focus(false);
        Check(!official.Blurred() && official.DialogueGain()==1,"native focus retained");
        official.Focus(true);
    };
    checkDefault();
    {
        Services replacement(extension);
        ClockLease temporary(replacement.Settings().clock);
        const auto changed=PlanFrameSteps(1.f,false,false);
        Check(changed.count==3 && std::abs(changed.seconds-.04f)<1e-6f,"clock override");
        float yaw=-8,pitch=5;int wheel=-2;
        replacement.Camera(C::story,yaw,pitch,wheel);
        Check(yaw==-8 && pitch==5 && wheel==-2,"story camera must retain ownership");
        replacement.Camera(C::scene,yaw,pitch,wheel);
        Check(yaw==-10 && pitch==-4 && wheel==2,"third-party camera");
        Check(replacement.Input(C::scene,"F8",true,1).consumed,"third-party routing");
        replacement.Focus(false);
        Check(replacement.Blurred() && replacement.DialogueGain()==0,"temporary audio focus");
    }
    checkDefault(); // disabling the extension restores the exact base lease
    Reject([]{Services invalid(ReadProfile("format=1\nsliceMs=0"));});
    Reject([]{Services invalid(ReadProfile("format=1\nfastSteps=500"));});
    Reject([]{Services invalid(ReadProfile("format=1\npitchPercent=401"));});
    Reject([]{Services invalid(ReadProfile("format=1\ninvertWheel=invalid"));});
}
void InputAndClocks(const Profile& profile){
    Services s(profile);
    Check(Only(s.Input(C::scene,"F8",true,10),"capture"),"X01 scene F8");
    Check(s.Input(C::scene,"F8",true,12,true).actions.empty(),"repeat triggered");
    s.Input(C::scene,"F8",false,20);
    Check(Only(s.Input(C::combat,"F8",true,30),"combatSpeed"),"X01 combat F8");
    s.Input(C::combat,"F8",false,40);
    s.Bind({C::combat,"F8","capture","a",G::tap});
    s.Bind({C::combat,"F10","switch","b",G::tap});
    s.Bind({C::combat,"Pad.Y","guard","system",G::tap,false});
    s.Bind({C::combat,"Pad.Y","formation","c",G::tap});
    for(auto key:{"F8","F10","Pad.Y"}){
        auto clash=s.Input(C::combat,key,true,100);
        Check(clash.consumed && clash.conflicts.size()==2 && clash.actions.empty(),"X01 overlap not diagnosed");
        s.Input(C::combat,key,false,110);
    }
    Check(!s.Rebind(C::combat,"system","guard","F1") && s.Rebind(C::combat,"a","capture","F1") &&
          s.Rebind(C::combat,"b","switch","F2") && s.Rebind(C::combat,"c","formation","F3"),"X01 rebind");
    Check(Only(s.Input(C::combat,"Pad.Y",true,120),"guard"),"wrong controller owner");
    Check(s.Input(C::menu,"Pad.Y",false,130).consumed,"controller release leaked into menu");
    Check(s.Input(C::dialogue,"Escape",true,150).actions.empty(),"X02 premature tap");
    Check(Only(s.Input(C::dialogue,"Escape",false,180),"confirm"),"X02 tap");
    s.Input(C::dialogue,"Escape",true,200);
    Check(Only(s.Tick(C::dialogue,600),"fast",Phase::begin),"X02 hold");
    auto accelerated=s.Advance(.01);
    Check(accelerated.story==.1 && accelerated.audio==.01 && accelerated.typewriter==.04,"mixed clock domains");
    Check(Only(s.Input(C::dialogue,"Escape",false,800),"fast",Phase::end),"long press also tapped");
    s.Input(C::dialogue,"Escape",true,900);
    Check(s.Input(C::flight,"Escape",false,950).consumed,"X02 release reached flight");
    Check(Only(s.Input(C::movie,"Escape",true,1000),"skipMovie"),"movie did not take priority");
    Check(s.Input(C::combat,"Escape",false,1010).consumed && s.Occupants(C::combat,"Escape").empty(),
          "movie release reached battle");
    s.Bind({C::scene,"Mouse.Left","follow","nav",G::hold});
    s.Bind({C::scene,"Mouse.Right","orbit","cam",G::hold});
    s.Input(C::scene,"Mouse.Left",true,1200);
    Check(Only(s.Tick(C::scene,1700),"follow",Phase::begin),"mouse long hold");
    Check(Only(s.Input(C::scene,"Mouse.Right",true,1800),"follow",Phase::cancel),"mouse takeover");
    s.Tick(C::scene,2400);
    Check(Only(s.Focus(false),"orbit",Phase::cancel) && s.Focus(false).actions.empty(),"focus did not cancel once");
    Check(s.DialogueGain()==0 && s.Settings().dialogueGain==.7f,"temporary focus persisted");
    s.MuteDialogue(true);s.Focus(true);
    Check(s.DialogueGain()==0,"focus gain overrode explicit mute");
    s.SetDialogueGain(3.f);
    Check(s.DialogueGain()==0,"amplification overrode explicit mute");
    s.MuteDialogue(false);
    Check(s.DialogueGain()==3.f,"dialogue amplification");
    Reject([&]{s.SetDialogueGain(3.1f);});
    s.SetDialogueGain(.5f);
    Check(s.DialogueGain()==.5f && s.TextRate()==4,"independent dialogue channels");
    s.Pause(true);
    auto paused=s.Advance(5);
    Check(!paused.story && !paused.audio && !paused.simulation && paused.ui>0 && paused.network==5,"X09 pause domains");
    Check(s.Step() && !s.Step() && s.Advance(2).combat==.017 && !s.Advance(.05).combat,"X09 step backlog");
    s.Pause(false);
    Check(s.Advance(.01).combat==.02,"X08 combat multiplier");
}

void Views(const Profile& profile,const std::filesystem::path& root){
    const Canvas canvas(1920,1080);
    const auto p=canvas.Project({400,300});
    Check(p.x==960 && p.y==540 && !canvas.Unproject({0,0}) && canvas.Hit({390,290,410,310},p,true,true) &&
          !canvas.Hit({390,290,410,310},p,false,true),"projection or hidden UI hit testing");
    Check(ResolveFont(profile.fonts,U'剑',[](auto font,char32_t){return font=="cjk";})=="cjk","font fallback");
    const auto ray=ScreenRay(p,1920,1080,{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1});
    Navigation nav;
    Check(ray && ray->nearPoint==Position{} && nav.Click(ray,[](const Ray& r){return std::vector{r.nearPoint,r.farPoint};}),
          "screen-space navigation");
    Check(!nav.Click(ray,[](const Ray&){return std::vector<Position>{};}) && nav.Route().empty(),"blocked route continued");
    pal4::NativeCombatSequence sequence;
    for(unsigned i=0;i<4;++i)sequence.players.push_back({i+1,i,"",float(i*16)});
    sequence.monsters.push_back({7,0,"",32});
    const Rect lane{0,100,800,200};
    const auto first=ProjectTurns(sequence,canvas,lane,true);
    Check(first.size()==5 && first[3].actor==4 && first[3].progress==48 && first.back().screen.x==960,"X08 stage");
    sequence.players[3].state_three=true;
    sequence.monsters.push_back({8,1,"",60});
    auto next=ProjectTurns(sequence,canvas,lane,true);
    Check(next.size()==5 && next.back().actor==8 && next[3].actor==7 && first[3].actor==4,"X08 stale turn order");
    Check(ProjectTurns({},canvas,lane,true).empty() && ProjectTurns(sequence,canvas,lane,false).empty(),"X08 stale HUD");

    std::filesystem::create_directories(root);
    FrameRecorder take(root),second(root);
    const std::array<std::uint8_t,8> bytes{1,2,3,4,5,6,7,8};
    const Pixels pixels{2,1,bytes,true};
    const auto output=take.Write(1,pixels);
    Check(std::filesystem::file_size(output)==62 && second.Write(1,pixels)!=output,"frame overwritten");
    Reject([&]{take.Write(1,pixels);});
    Reject([&]{take.Write(2,pixels,ImageFormat::png);});
    Reject([&]{FrameRecorder invalid(output);});
    Check(take.Write(2,pixels)!=output && take.Count()==2,"export retry");
}

void Media(){
    Speech speech;
    speech.Add({"side","q","actor","zh","","Hello world","fallback",1});
    speech.Add({"official","q","actor","zh","line.1","","original",2});
    speech.Add({"side","q","actor","zh","line.1","","priority",3});
    int starts{},stops{};
    auto start=[&](const auto&){++starts;return true;};
    auto stop=[&](const auto&){++stops;};
    Line line{"q","actor","zh","line.1","Hello world",1,1};
    Check(speech.Speak(line,start,stop) && speech.Active()->asset=="priority" &&
          !speech.Speak(line,start,stop) && starts==1,"voice restarted during text advance");
    line.id="unknown";++line.operation;
    Check(!speech.Speak(line,start,stop) && stops==1,"unknown numbered line stole text fallback");
    line.id.clear();line.text=" Hello\tworld ";++line.operation;
    Check(speech.Speak(line,start,stop) && speech.Active()->owner=="side","text fallback");
    line.quest="other";
    Check(!speech.Resolve(line),"same words stole another quest");
    speech.Cancel(stop);speech.Cancel(stop);
    Check(stops==2 && !speech.Complete(1,3),"stale scene playback completed");
    constexpr std::uint64_t size=8777826973ull;
    const Capabilities caps{{},{"HEVC/AAC"},size};
    Check(ChooseDecoder({"HEVC/AAC",size,false},caps).decoder==Decoder::software &&
          ChooseDecoder({"HEVC/AAC",size,true},caps).decoder==Decoder::unavailable &&
          ChooseDecoder({"HEVC/AAC",size+1,false},caps).reason=="stream.size","video capabilities");
    std::uint64_t requested{};
    StreamWindow stream(size,[&](auto offset,auto data){requested=offset;return data.size();});
    std::vector<std::uint8_t> block(131072);
    Check(stream.Read(block)==65536 && stream.Seek(size-3) && stream.Read(block)==3 && requested==size-3 &&
          !stream.Read(block) && !stream.Seek(size+1),"64-bit stream boundaries");
    stream.Cancel();
    Reject([&]{stream.Read(block);});
    Playback movie;std::uint64_t id=0;
    for(auto end:{End::completed,End::skipped,End::failed,End::cancelled}){
        ++id;
        Check(movie.Begin(1,id) && !movie.Begin(1,id) && !movie.Finish(2,id,end),"movie generation");
        if(end!=End::failed){
            Check(movie.Started(1,id) && movie.Synchronize(.5,.3)==Sync::wait &&
                  movie.Synchronize(.5,.8)==Sync::drop && movie.Synchronize(.51,.5)==Sync::present,"A/V sync");
        }
        const auto receipt=movie.Finish(1,id,end);
        Check(receipt && receipt->end==end && !movie.Finish(1,id,end) && !movie.Begin(1,id),"double completion");
    }
}
}

int main(int argc,char** argv){
    try{
        Check(argc==3 || argc==4,"presentation_tests services.txt output_directory [base-presentation.txt]");
        std::ifstream file(argv[1],std::ios::binary);
        Check(bool(file),"missing profile");
        std::string source((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        auto profile=ReadProfile(source);
        if(argc==4){
            std::ifstream base(argv[3],std::ios::binary);
            Check(bool(base),"missing base profile");
            OfficialAndReplacement(std::string(std::istreambuf_iterator<char>(base),{}),profile);
            std::cout<<"presentation: native baseline / signed-profile policies / disabled extension matched\n";
        }
        Reject([&]{ReadProfile(source+"\nunknown=x");});
        InputAndClocks(profile);
        Views(profile,argv[2]);
        Media();
        std::cout<<"presentation: X01 X02 X08 X09 routing, layout, navigation, export, speech and movie contracts passed\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
