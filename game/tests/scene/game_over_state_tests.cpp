#include "core/scene/game_over_state.h"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

void Check(bool value){if(!value)throw std::runtime_error("GameOver state contract failed");}
int main(){
    using pal4::portable::ChapterGameOverState;
    std::vector<std::string> events;std::vector<std::uint8_t> alpha;
    ChapterGameOverState state({[&]{events.emplace_back("reset");},[&]{events.emplace_back("open");},[&]{events.emplace_back("load");},[&]{events.emplace_back("close");},
        [&]{events.emplace_back("release");},[&](auto frame,auto width,auto height,auto value){
            Check(frame==1u && width==800u && height==600u);alpha.push_back(value);},
        [&]{events.emplace_back("logo");},800,600});
    Check(state.Id()==7u && state.CanRetire());Check(state.Enter(3u,0u));
    state.Render(1u);state.Update(2.5f);state.Render(1u);
    Check(alpha==std::vector<std::uint8_t>{255,127});Check((events==std::vector<std::string>{"reset","open","load","close"}));
    state.Update(2.5f);Check(events.back()=="logo");Check(state.NeedsLeave());
    state.Leave(0u);Check(events.back()=="release" && state.CanRetire());
    Check(state.Enter(3u,0u));state.Leave(0u);Check(state.CanRetire());
    bool rejected=false;try{state.Render(1u);}catch(const std::logic_error&){rejected=true;}Check(rejected);
    std::vector<std::string> failure;
    ChapterGameOverState bad({[&]{failure.emplace_back("reset");},[&]{failure.emplace_back("open");},
        [&]{failure.emplace_back("load");throw std::runtime_error("missing image");},[&]{failure.emplace_back("close");},
        [&]{failure.emplace_back("release");},[](auto,auto,auto,auto){},[]{},800,600});
    rejected=false;try{(void)bad.Enter(3u,0u);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && bad.CanRetire());Check((failure==std::vector<std::string>{"reset","open","load","close"}));
}
