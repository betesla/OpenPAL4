#include "../../core/combat/formation_control.h"
#include <iostream>

using namespace pal4::mods;
namespace {
void check(bool valid){if(!valid)throw std::runtime_error("formation control assertion");}
void reject(auto run){
    try{run();}catch(const std::exception&){return;}
    throw std::runtime_error("accepted invalid formation control");
}
}
int main()try{
    using namespace pal4::mods::formation;
    const auto doc=Json::parse(R"({"format":1,"title":"Order","keyboard":"F10","gamepad":"Pad.Y",
      "setting":"expand","modes":[{"limit":3},{"limit":4,"positions":[[-90,198],[-32,156],[32,156],[90,198]]}]})");
    const auto base=ReadFormation(Json{{"limit",4}});
    auto settings=Json{{"expand",true}};
    auto policy=parse(doc,base,settings);
    check(policy.initial && policy.modes[1].layout.has_value() && !policy.modes[0].layout);
    settings["expand"]=false;
    check(!parse(doc,base,settings).initial);
    auto bad=doc;
    bad["modes"][1]["positions"][0]={-32,156};
    reject([&]{parse(bad,base,settings);});
    bad=doc;bad["modes"][1]["limit"]=5;
    reject([&]{parse(bad,base,settings);});
    bad=doc;bad["keyboard"]="Escape";
    reject([&]{parse(bad,base,settings);});
    auto trial=base;trial.temporary_roles={1001};
    reject([&]{parse(doc,trial,settings);});
    Selector input(policy.initial);
    check(!input.toggle(Input::keyboard));
    input.enter(Page::field);
    check(!input.toggle(Input::pointer) && !input.toggle(Input::pad));
    check(input.toggle(Input::keyboard) && !input.applied);
    input.enter(Page::queue);
    input.observeNeutral(false);
    check(!input.toggle(Input::pad) && !input.toggle(Input::pointer));
    input.observeNeutral(true);
    check(input.toggle(Input::pointer) && input.applied);
    input.focus(false);input.focus(true);
    check(!input.toggle(Input::pad));
    input.observeNeutral(true);
    check(input.toggle(Input::pad) && !input.applied);
    input.enter(Page::battle);
    check(!input.toggle(Input::pointer) && !input.toggle(Input::pad));
    check(input.toggle(Input::keyboard) && input.selected && !input.applied);
    input.enter(Page::battle);check(!input.applied);
    input.enter(Page::field);check(input.applied);

    Library files;auto& p=files["owner"];p.verified_signer="pin";
    p.manifest["digest"]="one";
    p.manifest["resources"]={{resource,"content/control.json"},{lineupResource,"content/lineup.json"}};
    p.files["content/control.json"]=doc.dump();p.files["content/lineup.json"]=R"({"limit":4})";
    Json lock={{"resources",{{resource,"owner"},{lineupResource,"owner"}}},
               {"packages",{{"owner",{{"digest","one"}}}}},{"settings",{{"owner",settings}}}};
    ValidateFormationControl(lock,files);
    lock["resources"][lineupResource]="foreign";reject([&]{ValidateFormationControl(lock,files);});
    lock["resources"][lineupResource]="owner";
    lock["resources"]["combat/rate/other"]="owner";
    p.manifest["resources"]["combat/rate/other"]="content/rate.json";
    p.files["content/rate.json"]=R"({"next":["F10"]})";
    reject([&]{ValidateFormationControl(lock,files);});
    p.files["content/rate.json"]=R"({"next":["F8"]})";
    ValidateFormationControl(lock,files);
    p.verified_signer.clear();reject([&]{ValidateFormationControl(lock,files);});

    // Use a real object identity without pulling in any PlayerRoster methods.
    namespace fd=pal4::portable::formation_detail;
    const auto original=fd::CapturePositions();
    fd::PoseLease pose;
    check(original==pal4::portable::kCombatPlayerFormation && !fd::PoseLease::active);
    pose.reset();check(fd::CapturePositions()==original);
    std::cout<<"PASS lineup policy, seat ownership, queue edge, next-battle changes\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
