// The same game-thread adapter used by the SDL owner; no guest or SDL DLL is
// needed to exercise stale-page, manual-confirm and lifecycle guards.
#include "app/sdl/dialogue_advance_policy.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace pal4;
using namespace pal4::mods::rules;
struct Page {
    std::uint64_t generation=1,id=101;
    unsigned page=0,length=10,voice=41;
    bool finished=false,last=true;
};
struct Dialogue {
    bool visible=true;
    Page current;
    Page PageStatus() const {return current;}
    bool Visible() const {return visible;}
} dialogue;
struct Sound {
    bool playing{};
    bool SamplePlaying(unsigned id) const {return id==41 && playing;}
};
struct Host {
    Dialogue* dialog{};
    Sound* sound_services{};
    std::ostringstream trace;
};
bool mounted=true,stale=false,bad=false;
unsigned calls{};
bool boundApi(std::string_view api) noexcept {return mounted && api=="pal4.rules.dialogue";}
bool decidePage(std::string_view api,std::string_view name,std::span<const Input> input,
                std::span<const Output> output) noexcept {
    ++calls;
    if(!boundApi(api) || name!="advancePage" || input.size()!=7 || output.size()!=1 ||
       output[0].name!=std::string_view{"confirm"} || !output[0].integral ||
       output[0].low!=0 || output[0].high!=1)return false;
    auto field=[&](std::string_view key){
        for(const auto& f:input)if(key==f.name)return f.value;
        return -1.;
    };
    if(field("length")!=10 || field("page")!=dialogue.current.page ||
       field("voiced")!=bool(dialogue.current.voice))return false;
    if(stale)++dialogue.current.generation;
    const bool wait=field("finished") && field("last") && field("speaking");
    output[0].value=(field("elapsedMs")>=200 && !wait)?1:0;
    return !bad;
}
void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
}

int main() {
    Sound sound{true};
    Host h{&dialogue,&sound,{}};
    pal4::sdl_game::DialogueAdvancePolicy policy;
    auto tick=[&](bool available=true,double dt=.1){return policy.Tick(h,dt,available);};
    require(!tick(),"no service");
    dispatch={boundApi,decidePage};
    dialogue.visible=false;
    require(!tick(),"hidden dialog");
    dialogue.visible=true;
    dialogue.current.id=0;
    require(!tick() && calls==0,"no layout");
    dialogue.current.id=101;
    require(!tick() && tick() && !tick(),"exactly one reveal");
    dialogue.current.finished=true;
    require(!tick() && !tick() && !tick(),"speech still playing");
    sound.playing=false;
    require(tick() && !tick(),"one close after voice");
    ++dialogue.current.page;
    dialogue.current.last=false;
    sound.playing=true;
    require(!tick() && tick(),"long recording across pages");
    ++dialogue.current.page;
    dialogue.current.last=true;
    dialogue.current.voice=0;
    require(!tick() && !tick(false) && !tick() && tick(),"modal or manual input resets dwell");
    ++dialogue.current.id;
    require(!tick(true,60),"long frame cannot skip immediately");
    ++pal4::mods::contentRevision;
    require(!tick(),"reload invalidates previous dwell");
    stale=true;
    require(!tick(),"service changed page");
    stale=false;
    require(!tick(),"new generation");
    bad=true;
    require(!tick(),"invalid decision must preserve manual control");
    bad=false;
    mounted=false;
    const auto count=calls;
    require(!tick() && calls==count,"detached provider");
    mounted=true;
    require(!tick() && tick(),"fresh timer after activation");
    dispatch={};
    std::cout<<"PASS dialogue advance guards\n";
}
