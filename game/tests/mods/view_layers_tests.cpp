#include "core/combat/combat_view_action.h"
#include "core/mods/view_layers.h"
#include "core/mods/input_action.h"
#include "core/mods/view_travel.h"
#include "core/mods/scene_control.h"
#include <iostream>

int main(){
    using namespace pal4::mods;
    using J=nlohmann::json;
    auto check=[](bool ok){if(!ok)throw std::runtime_error("view layer test failed");};
    {
        TravelHandoffClock wait;
        wait.start(100);
        check(!wait.stalled(12100,false)); // synchronous load
        check(!wait.stalled(23500,true)); // arena exists, not yet ready
        check(wait.elapsed(23500)==23400);
        for(unsigned i=1;i<=32;++i)check(!wait.stalled(23500+i*250,true));
        check(wait.stalled(31501,true)); // repeated destination samples do not extend the wait
        wait.start(0xfffffff0u);
        check(wait.elapsed(16u)==32u && !wait.stalled(16u,false));
        for(unsigned i=1;i<=31;++i)check(!wait.stalled(16+i*250,false));
        check(!wait.stalled(8050,true)); // arriving at the deadline renews the budget once
        check(!wait.stalled(20100,false));
    }
    {
        using Frame=pal4::portable::CombatFocusFrame;
        Frame f;
        f.partyHp={{9,30},{23,40}};
        f.enemyHp={{55,4},{88,6}};
        check(!f.valid);
        auto menu=f;
        menu.finish(9,0,0);
        check(menu.mode=="command" && menu.acting==9 && !menu.target);
        auto pick=f;
        pick.finish(9,23,88);
        check(pick.mode=="select" && pick.acting==23 && pick.selected==88 && pick.target==88);
        auto fight=f;
        fight.append(9,{"attack","return",55},false);
        fight.append(88,{"stunt","perform",23},false);
        fight.append(23,{},true);
        fight.append(9,{},false);
        fight.append(999,{"magic","perform",9},false);
        fight.finish(9,9,55);
        check(fight.mode=="action" && fight.acting==88 && fight.target==23 &&
              fight.selected==55 && fight.wounded.size()==1 && fight.wounded.contains(23));
        auto reaction=f;
        reaction.append(23,{},true);
        reaction.finish(9,0,0);
        check(reaction.mode=="reaction" && !reaction.acting && !reaction.target);
        auto stale=f;
        stale.append(9,{"magic","perform",404},false);
        stale.finish(0,0,0);
        check(!stale.target && stale.acting==9);
    }
    const auto input=J::parse(R"([{"id":"swap","key":"PageDown","touch":[0.25,0,0.25,0.2]},{"id":"menu","touch":[0.5,0,0.25,0.2]}])");
    auto match=[](std::string_view key){return key=="PageDown";};
    check(ResolveAction(input,true,0,0,match)=="swap");
    check(ResolveAction(input,false,.25f,.1f,match)=="swap");
    check(ResolveAction(input,false,.5f,.1f,match)=="menu");
    check(ResolveAction(input,false,.75f,.1f,match).empty());
    check(ResolveAction(input,false,.25f,.2f,match).empty());
    auto reject=[&](std::string_view key,J j){
        try{ValidateViewLayer(key,j.dump());}catch(const std::exception&){return;}
        throw std::runtime_error("accepted invalid view layer: "+j.dump());
    };
    constexpr auto camera="camera/layer/test";
    constexpr auto outfit="outfit/layer/test";
    constexpr auto route="travel/presentation";
    auto first=J::parse(R"({"schema":1,"order":2,"joint":1001,"seconds":3,"collision":true,"keys":[[0,[1,2,3]],[1,[5,6,7]]]})");
    auto c=ReadViewLayer(camera,first.dump());
    check(c.sample(-1)[0]==1 && c.sample(.5f)[0]==3 && c.sample(1)[2]==7);
    auto bad=first;bad["keys"][1][0]=0;reject(camera,bad);
    bad=first;bad["seconds"]=0;reject(camera,bad);
    bad=first;bad["pointer"]=1;reject(camera,bad);
    auto color=J::parse(R"({"schema":1,"order":2,"joint":-1,"hook":"HEAD","atomic":-1,"material":0,"weight":0.2,"seconds":2,"keys":[[0,[1,0,0]],[1,[0,0,1]]]})");
    check(ReadViewLayer(outfit,color.dump()).sample(.5f)[2]==.5f);
    bad=color;bad["hook"]="";reject(outfit,bad);
    bad=color;bad["keys"][0][1][0]=1.1;reject(outfit,bad);
    auto ride=J::parse(R"({"schema":1,"speed":1,"keys":[[0,[0,0,0]],[0.5,[80,20,0]],[1,[0,0,0]]],"mesh":[[[0,0,0],[1,2,3],[0,1,0],[1,0,1]]]})");
    auto track=ReadViewLayer(route,ride.dump());
    check(track.mesh.size()==1 && track.sample(.25f)[0]==40 && track.sample(.75f)[1]==10);
    bad=ride;bad["mesh"]=J::array();reject(route,bad);
    bad=ride;bad["keys"][1][1][2]=50;reject(route,bad);
    bad=ride;bad["keys"][2][1][0]=1;reject(route,bad);
    bad=ride;bad["speed"]=-1;reject(route,bad);
    ride["schema"]=2;ride["tangent"]=true;
    ride["framing"]={{140,60,0},{230,50,20},{140,60,0}};
    ride["attitude"]={{0,0,0},{2,12,21},{0,0,0}};
    track=ReadViewLayer(route,ride.dump());
    check(TrackHeading(track,.25f,1000)>0 && TrackHeading(track,.75f,1000)<0);
    check(ViewLayer::sample(track.attitude,.5f)[2]==21);
    bad=ride;bad["framing"][1][0]=0;reject(route,bad);
    bad=ride;bad["attitude"][0][2]=-86;reject(route,bad);
    bad=ride;bad["attitude"].erase(1);reject(route,bad);
    auto pose=J::parse(R"({"schema":1,"model":"101","role":0,"frames":134,"frame":70,"seconds":2,"order":2,"keys":[[0,[1,0,0]],[1,[1,0,0]]]})");
    check(ReadViewLayer("pose/layer/left",pose.dump()).frame==70);
    bad=pose;bad["frame"]=134;reject("pose/layer/left",bad);
    reject("outfit/slot/left",pose);
    pose["mesh"]=ride.at("mesh");
    check(ReadViewLayer("outfit/slot/left",pose.dump()).frames==134);
    reject("pose/layer/left",pose);
    auto sample=J::parse(R"({"groups":[{"owner":-1,"count":1,"offset":[0,0,0]}],"path":[0,342,0],"attitude":[0,0,5],"camera":[230,70,0],"speed":0.7,"intensity":1,"wind":1,"pan":0,"aim":22,"fov":62,"poses":[{"phase":0,"sink":1,"lean":0,"twist":0,"sway":0,"wrist":1}]})");
    check(TravelOutput::parse(sample,1,true).groups.at(0).owner==-1);
    auto fails=[](J j){
        try{(void)TravelOutput::parse(j,1,true);}catch(const std::exception&){return;}
        throw std::runtime_error("accepted invalid director response");
    };
    auto fly=sample;
    fly["carriers"]=J::parse(R"([{"offset":[0,93,36],"angles":[-2,3,4]}])");
    fly["flyby"]={100,43,-250,20,-22};
    auto move=TravelOutput::parse(fly,1,true);
    check(move.roadside && move.flyby[2]==-250 && move.carriers.at(0).offset[1]==93);
    bad=fly;bad["flyby"][2]=1;fails(bad);
    bad=fly;bad["carriers"][0]["angles"][1]=46;fails(bad);
    bad=fly;bad["carriers"]=J::array();fails(bad);
    bad=sample;bad["groups"][0]["count"]=2;fails(bad);
    bad=sample;bad["groups"][0]["owner"]=1;fails(bad);
    bad=sample;bad["speed"]=0;fails(bad);
    bad=sample;bad["poses"][0]["wrist"]=2;fails(bad);
    bad=sample;bad["path"][2]=12;fails(bad);
    auto config=J::parse(R"({"schema":1,"flight":true,"pointer":true,"director":"director","bindings":[{"id":"takeoff","key":"T","touch":[0.7,0.1,0.2,0.15]}]})");
    check(ReadSceneControl(config.dump())==config);
    auto rejectControl=[](J j){
        try{(void)ReadSceneControl(j.dump());}catch(const std::exception&){return;}
        throw std::runtime_error("accepted invalid scene control");
    };
    bad=config;bad["bindings"][0]["touch"][2]=.9;rejectControl(bad);
    bad=config;bad["bindings"].push_back(config["bindings"][0]);rejectControl(bad);
    bad=config;bad["bindings"][0]["address"]=5;rejectControl(bad);
    auto owned=config;
    owned["carrier"]=J::parse(R"({"type":0,"fallback":["WTA","WTA1"],"poses":{"101":["Z14",34]},"title":"Select","confirm":"Use","fps":30,"length":145})");
    owned["bindings"].push_back({{"id","lift"},{"air",true},{"setting","lift"}});
    check(ReadSceneControl(owned.dump())==owned);
    bad=owned;bad["carrier"]["fallback"][0]="../bad";rejectControl(bad);
    bad=owned;bad["carrier"]["fps"]=0;rejectControl(bad);
    bad=owned;bad["flight"]=false;rejectControl(bad);
    bad=owned;bad["bindings"][1]["setting"]="other";rejectControl(bad);
    // RenderWare right points to screen left. Confirm centre, sign and normalisation.
    using V=steering::V;
    auto pick=[](float u,float v){return steering::ray({0,0,1},{1,0,0},{0,1,0},{1,.75f},u,v);};
    check(pick(.5f,.5f)==V{0,0,1});
    auto dir=pick(.8f,.8f);
    check(dir[0]<0 && dir[1]<0 && std::abs(std::hypot(dir[0],dir[1],dir[2])-1)<.0001f);
    // Segment test, not a blocked-cell test: cutting an impassable corner must fail.
    auto wall=[](V a,V b)->std::optional<V>{
        if((a[0]<15)!=(b[0]<15)){
            auto crossing=a[2]+(b[2]-a[2])*(15-a[0])/(b[0]-a[0]);
            if(std::abs(crossing)<16)return {};
        }
        return b;
    };
    auto path=steering::plan({0,0,0},{40,0,0},10,wall);
    check(path.size()>2 && path.back()==V{40,0,0});
    V cursor{};
    for(auto node:path){check(wall(cursor,node).has_value());cursor=node;}
    check(steering::plan({0,0,0},{40,0,0},10,wall,1).empty());
    check(steering::plan({0,0,0},{40,0,0},10,[](V,V)->std::optional<V>{return {};} ).empty());
    check(steering::plan({0,0,0},{3000,0,0},10,wall).empty());
    std::cout<<"view layers and scene control: ok\n";
}
