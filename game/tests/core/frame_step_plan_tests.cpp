#include "../../app/sdl/frame_step_plan.h"
#include <cmath>
#include <initializer_list>
#include <stdexcept>

int main() {
    using pal4::sdl_game::PlanFrameSteps;
    const auto check=[](bool value){if(!value)throw std::runtime_error("frame step plan");};
    for (const unsigned fps : {60u,30u,15u,10u}) {
        double elapsed=0;
        for(unsigned frame=0;frame<fps;++frame){
            const auto plan=PlanFrameSteps(1.f/fps,false,false);
            check(plan.count>=1 && plan.count<=3 && plan.seconds<=.050001f);
            elapsed+=plan.count*plan.seconds;
        }
        check(std::abs(elapsed-1.)<.0001);
    }
    const auto stalled=PlanFrameSteps(2.f,false,false);
    check(stalled.count==3 && std::abs(stalled.count*stalled.seconds-.15f)<.00001f);
    const auto fixed=PlanFrameSteps(.5f,true,false);
    check(fixed.count==1 && fixed.seconds==.017f);
    const auto fast=PlanFrameSteps(.1f,false,true);
    check(fast.count==10 && fast.seconds==.05f);
    const auto fixedFast=PlanFrameSteps(.1f,true,true);
    check(fixedFast.count==10 && fixedFast.seconds==.017f);
}
