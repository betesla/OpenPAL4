#include "test_taiping_driver.h"
#include "../../app/sdl/taiping_test_options.h"
#include <sstream>
#include <stdexcept>

using namespace pal4::sdl_game;
static void Check(bool value){if(!value)throw std::runtime_error("Taiping input contract failed");}
int main(){
    Check(TaipingSpeedTestAllowed(true,true));
    Check(!TaipingSpeedTestAllowed(false,true) && !TaipingSpeedTestAllowed(true,false));
    std::istringstream first("100 0\n"),second("100 0\n");
    TaipingDriver driver(first,second);
    TaipingObservation state{"M02","1","unrelated",20200,0,0,0,true,true,true,false,false};
    Check(!driver.Sample(state).movement.confirm);
    state.selected="LinkObj01";state.combat=true;
    std::istringstream pathA("100 0\n"),pathB("100 0\n");TaipingDriver unowned(pathA,pathB);
    Check(unowned.Sample(state).failed);
    state.normal_combat_driver=true;state.dialog=true;
    for(int i=0;i<25000;++i){
        const auto handoff=driver.Sample(state);
        Check(!handoff.failed && !handoff.done && !handoff.dialog_confirm &&
              !handoff.movement.confirm && handoff.boundary=="combat_handoff");
    }
    state.combat=false;state.dialog=false;
    state.modal=true;Check(!driver.Sample(state).movement.confirm);
    state.modal=false;Check(driver.Sample(state).boundary=="combat_resumed");
    state.modal=false;Check(driver.Sample(state).movement.confirm);
    Check(!driver.Sample(state).movement.confirm);
    for(int i=0;i<28;++i)Check(!driver.Sample(state).movement.confirm);
    Check(driver.Sample(state).movement.confirm);
    state.modal=true;for(int i=0;i<60;++i)Check(!driver.Sample(state).movement.confirm);state.modal=false;
    state.scene="3";Check(driver.Sample(state).boundary=="m02_3_arrived");
    state.world="Q02";state.scene="Q02";state.story=20300;state.control=false;Check(!driver.Sample(state).done);
    state.control=true;Check(driver.Sample(state).done);
    std::istringstream a("100 0\n"),b("100 0\n");TaipingDriver wrong(a,b);
    state.world="M02";state.scene="1";state.story=20201;Check(wrong.Sample(state).failed);
    std::istringstream c("100 0\n"),d("100 0\n");TaipingDriver later(c,d);
    state.story=20200;Check(later.Sample(state).movement.confirm);
    state.scene="3";Check(later.Sample(state).boundary=="m02_3_arrived");
    state.world="Q02";state.scene="Q02";state.story=20600;state.dialog=true;
    const auto too_late=later.Sample(state);
    Check(too_late.failed && !too_late.dialog_confirm && !too_late.movement.confirm);
}
