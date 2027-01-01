#include "core/extensions/presentation/story_clock.h"
#include "ui/game/dialog_typewriter.h"
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
using namespace pal4::presentation;
constexpr std::string_view dialogue="presentation/dialogue-clock",story="presentation/story-clock";
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void reject(std::string_view name,std::string text){
    try{(void)ReadStoryClock(name,text);}
    catch(const std::invalid_argument&){return;}
    throw std::runtime_error("invalid clock accepted: "+text);
}
std::string file(const char* path){
    std::ifstream input(path,std::ios::binary);
    require(bool(input),"cannot read clock source");
    return {std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
}

// Same local subdivision as DialogServices::Advance, with the real UTF-32
// layout indices, line-break and node transitions used by native playback.
int frames(unsigned percent){
    using namespace pal4::portable;
    const std::array lines{DialogRevealNode{0,8,0,false},DialogRevealNode{8,8,0,true},
                           DialogRevealNode{8,17,1,false},DialogRevealNode{17,18,1,true},
                           DialogRevealNode{18,29,2,false}};
    DialogTypewriter page;
    page.Configure(lines,0,29);
    const float rate=percent/100.f;
    auto ticks=static_cast<unsigned>(std::ceil(rate));
    int frames=0;
    while(!page.Cursor().finished && ++frames<512){
        const auto before=page.Shown();
        for(unsigned i=0;i<ticks;++i)page.Advance(.017f*rate/ticks,.04f);
        require(page.Shown()>=before && page.Shown()<=29,"invalid Unicode cursor");
    }
    require(page.Cursor().finished && page.Shown()==29,"page truncation");
    return frames;
}
void check(const std::string& a,const std::string& b){
    auto text=ReadStoryClock(dialogue,a),speed=ReadStoryClock(story,b);
    require(text.percent==400 && text.steps==1 && text.key.empty(),"dialogue scope");
    require(speed.key=="Escape" && speed.steps==4 && speed.percent==100 && speed.panel,"story scope");
    auto gated=ReadStoryClock(dialogue,"format=1\ntextPercent=400\nenabledSetting=on\nenabledAction=change");
    require(gated.enabledSetting=="on" && gated.enabledAction=="change","gate declaration");
    DialogueGate gate{"owner",gated.enabledAction,7,false};
    require(gate.effective(400)==0 && !gate.receipt("other","change",1,7) &&
            !gate.receipt("owner","change",1,6) && !gate.receipt("owner","wrong",1,7) &&
            !gate.receipt("owner","change",2,7) && !gate.enabled,"gate accepted foreign, stale or invalid receipt");
    require(gate.receipt("owner","change",1,7) && gate.effective(400)==400,"clock on");
    require(gate.receipt("owner","change",0,7) && gate.effective(400)==0,"clock off");
    require(DialogueGate{}.effective(400)==400,"legacy clock");
    reject(dialogue,"format=1\ntextPercent=400\nenabledAction=change");
    reject(dialogue,"format=1\ntextPercent=400\nenabledSetting=bad/../setting");
    reject(story,"format=1\nsteps=3\npanel=on\nenabledSetting=on");
    auto normal=frames(100),fast=frames(text.percent);
    require(fast==(normal+3)/4,"wrong reveal timing");
    using Route=StoryGesture::Route;
    StoryGesture t;
    t.configure(speed);
    auto key=[&](bool down,unsigned ms,bool allowed=true){return t.key("Escape",down,false,ms,allowed);};
    require(key(true,0,false)==Route::pass,"field key swallowed");
    require(t.key("Return",true,false,0,true)==Route::pass,"another key intercepted");
    require(key(true,1)==Route::consume && !t.tick(350,true,true) && key(false,350)==Route::tap,"short press");
    require(key(false,351)==Route::pass,"duplicate release");
    require(key(true,500)==Route::consume && t.key("Escape",true,true,700,true)==Route::consume,"repeat");
    require(t.tick(850,true,true) && t.fast() && !t.tick(851,true,true),"hold threshold");
    require(t.multiplier(true,false,false)==4 && t.multiplier(false,false,false)==1 &&
            t.multiplier(true,true,false)==1 && t.multiplier(true,true,true)==4,"clock domain");
    require(t.tick(950,true,true) && !t.tick(1050,true,false),"dialogue confirm cadence");
    require(key(false,1050)==Route::consume && !t.fast(),"release emitted a tap");
    key(true,1100);require(key(false,1600)==Route::consume,"stall crosses threshold");
    key(true,1800);t.tick(2200,true,true);t.focus(false);
    require(!t.fast() && t.multiplier(true,true,true)==1 && key(false,2222)==Route::pass,"focus leak");
    t.focus(true);key(true,2400);t.tick(2800,true,true);t.tick(2900,false,true);
    require(!t.fast() && !t.tick(3000,true,true),"choice boundary leaked");
    key(true,3200);t.configure({});require(!t.fast() && key(false,3210)==Route::pass,"hot unload");
    require(t.multiplier(true,true,true)==1,"panel remained installed");
    for(const auto* source:{"format=1\ntextPercent=0","format=1\ntextPercent=801",
            "format=1\ntextPercent=400\ntextPercent=400","format=1\ntextPercent=400\nkey=Escape"})
        reject(dialogue,source);
    for(const auto* source:{"format=1\nsteps=4","format=1\nkey=Escape\nsteps=11",
            "format=1\nsteps=4\nkey=Kill","format=1\nsteps=4\nkey=Tab\nholdMs=1",
            "format=1\nsteps=4\nkey=Tab\nadvanceMs=1","format=1\nkey=Tab\nsteps=4\ntextPercent=100"})
        reject(story,source);
    std::cout<<"PASS dialogue frames="<<normal<<" -> "<<fast<<", press, release, scope, focus, unload and invalid profiles\n";
}
}
int main(int argc,char** argv){
    try{
        require(argc==1 || argc==3,"expected [DIALOGUE_CLOCK STORY_CLOCK]");
        check(argc==3?file(argv[1]):"format=1\ntextPercent=400\n",
              argc==3?file(argv[2]):"format=1\nkey=Escape\nholdMs=350\nsteps=4\nadvanceMs=100\npanel=on\n");
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
