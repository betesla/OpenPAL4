#include "core/session/game_clock.h"
#include <iostream>
#include <limits>
#include <stdexcept>
using pal4::portable::GameClock;
int main(){try{
    auto check=[](bool ok){if(!ok)throw std::runtime_error("original game clock contract failed");};
    GameClock clock;check(clock.Elapsed()==0 && clock.Offset()==0);
    check(!clock.Advance(0) && !clock.Advance(1)); // Original strict remaining < delta, not <=.
    check(clock.Advance(.25f) && clock.Elapsed()==1);check(!clock.Advance(.75f));
    check(clock.Advance(.125f) && clock.Elapsed()==2);
    clock.Reset();check(clock.Elapsed()==0 && clock.Offset()==0);
    check(clock.Advance(3.5f) && clock.Elapsed()==1); // At most one invocation per frame.
    check(!clock.Advance(0));check(clock.Advance(.125f) && clock.Elapsed()==2);
    for(float delta:{-1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        bool rejected=false;try{clock.Advance(delta);}catch(const std::invalid_argument&){rejected=true;}check(rejected && clock.Elapsed()==2);
    }
    const auto first_save=clock.Offset()+clock.Elapsed();
    clock.Restore(first_save);
    check(clock.Offset()==first_save && clock.Elapsed()==0);
    check(clock.Advance(1.125f));
    const auto second_save=clock.Offset()+clock.Elapsed();
    check(second_save==first_save+1);
    clock.Restore(second_save);
    check(clock.Offset()==second_save && clock.Elapsed()==0);
    std::cout<<"game timer strict boundary/overrun/reset/invalid input/save restore passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
