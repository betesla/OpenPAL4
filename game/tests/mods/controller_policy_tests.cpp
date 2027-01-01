// Link portable_placement and use the same C++20/header paths as the mod tests.
#include "core/mods/controller_policy_file.h"
#include "core/session/modern_gamepad.h"
#include "core/session/controller_navigation.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace pal4;
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void NavigationContract(){
    using View=modern::PadView;
    struct Button{bool held{},pressed{};};
    struct Frame {
        bool up{},down{},left{},right{};
        Button next_page,previous_page,next_category,previous_category;
    };
    modern::ControllerNavigation nav;
    bool up=false,down=false,left=false,right=false;
    std::array<bool,4> sys{};
    auto step=[&](View view,std::uint32_t now,bool dpad,bool stick,bool page,bool trigger){
        Frame f;
        f.right=dpad;
        f.next_page.held=page;
        f.previous_category.held=trigger;
        modern::GamepadDigitalAxes axes{};
        axes.right=stick;
        nav.update(view,f,axes,now,up,down,left,right,sys);
        require(right==sys[3],"System and D-pad must agree");
        const int result=(f.right && !right ? 1 : 0) | (f.next_page.pressed ? 2 : 0) |
                         (f.previous_category.pressed ? 4 : 0);
        sys[3]=right=f.right;
        return result;
    };
    // Native event sampling owns initial shoulder/trigger presses.
    require(step(View::system,1,true,false,true,true)==1,"initial direction");
    require(step(View::system,300,false,true,true,true)==0,"no double or early edge");
    require(step(View::system,301,false,true,true,true)==7,"held stick and pages");
    require(step(View::system,410,true,true,true,true)==0,"110ms interval");
    require(step(View::system,411,true,true,true,true)==7,"coalesced direction");
    require(step(View::system,1200,true,false,true,true)==7,"slow frame one repeat");
    require(step(View::shop,1201,true,false,true,true)==0,"reset on view change");
    require(step(View::shop,1501,true,false,true,true)==3,"trade shoulder not trigger");
    require(step(View::wheel,1600,false,true,true,true)==0,"wheel owns stick");
    require(step(View::wheel,2000,false,true,true,true)==0,"no phantom menu");
    require(step(View::field,2500,false,true,true,true)==0,"field never repeats");
    constexpr std::uint32_t late=0xffffff00u;
    require(step(View::combat,late,true,false,false,false)==1,"combat edge");
    require(step(View::combat,43,true,false,false,false)==0,"wrap early");
    require(step(View::combat,44,true,false,false,false)==1,"wrap repeat");
    require(step(View::combat,50,false,false,false,false)==0,"release");
    require(step(View::combat,51,true,false,false,false)==1,"repress");
}
int main(int argc,char** argv)try{
    NavigationContract();
    using J=mods::controls::Document;
    require(argc==2,"pass pal4plus.gamepad project");
    const auto root=std::filesystem::path(argv[1]);
    std::ifstream f(root/"mod.json");
    const auto m=J::parse(f);
    const std::string id=m.at("id"),key="input/controller";
    J lock;
    lock["resources"][key]=id;
    auto& options=lock["settings"][id];
    for(const auto& [name,spec]:m.at("settings").items())options[name]=spec.at("default");
    auto load=[&]{return mods::input::ReadController(lock,[&](auto k,auto owner){
        require(owner==id,"provider changed");
        std::ifstream stream(root/m.at("resources").at(k).template get<std::string>());
        return J::parse(stream).dump();
    });};
    const portable::ControlCameraBasis camera{{1,0,0},{0,0,1}};
    auto plan=[&]{return portable::PlanModernGamepad(0,.65f,camera,0,.05f);};
    auto& lease=mods::input::controllerLease;
    lease={load(),true,true};
    require(plan().mode==0 && lease.policy.cursorDelay==250 && lease.policy.wheel,"default controls");
    options["run_threshold"]=25;options["fast_run_threshold"]=40;
    options["invert_camera_y"]=true;options["camera_sensitivity"]=240;
    lease.policy=load();
    require(plan().mode==2 && std::abs(portable::ModernGamepadCameraDelta(0,1,.5f)[1]-24.f)<.01f,"camera or speed");
    options["run_threshold"]=95;
    lease.policy=load();
    require(lease.policy.fast>lease.policy.run,"invalid threshold order");
    options["camera_sensitivity"]=361;
    bool denied=false;
    try{(void)load();}catch(const std::exception&){denied=true;}
    require(denied,"oversized camera speed accepted");
    lease={};
    require(plan().mode==0 && portable::ModernGamepadCameraDelta(0,1,.5f)[1]<0,"not restored");
    using B=modern::Xbox360Button;
    std::array<bool,modern::kXbox360ButtonCount> current{},old{};
    modern::GamepadCombatSubstitutionState state;
    current[unsigned(B::left_trigger)]=current[unsigned(B::a)]=true;
    auto replacement=modern::BuildGamepadCombatSubstitutionPlan(true,current,old,state);
    require(replacement.slot==1 && !replacement.buttons[unsigned(B::a)],"swap");
    old=current;current[unsigned(B::left_trigger)]=false;
    replacement=modern::BuildGamepadCombatSubstitutionPlan(true,current,old,state);
    require(replacement.slot<0 && !replacement.buttons[unsigned(B::a)],"action leaked after LT");
    std::cout<<"controller contracts OK\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
