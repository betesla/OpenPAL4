#include "core/mods/combat_hud_file.h"
#include <iostream>
#include <limits>

namespace {
namespace hud=pal4::mods::hud;
using Json=nlohmann::json;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void reject(auto fn){
    try{fn();}catch(const std::exception&){return;}
    throw std::runtime_error("invalid HUD accepted");
}
void projection(){
    pal4::portable::RenderCamera camera;
    for(const auto [width,height]:std::array<std::array<int,2>,4>{{{800,600},{2560,1080},{800,1280},{1920,1080}}}){
        const auto center=hud::Project(camera,{0,0,10},-4,width,height);
        require(center && center->x==width/2 && center->y==height/2,"center");
        const auto side=hud::Project(camera,{5,0,10},-4,width,height);
        require(side && side->x==width/4,"projection must cover the full viewport");
        const auto clipped=hud::Project(camera,{0,40,10},-20,width,height);
        require(clipped && clipped->y==0 && clipped->x==width/2,"large actor crosses top edge");
        require(!hud::Project(camera,{0,40,10},11,width,height),"entirely above");
        require(!hud::Project(camera,{11,40,10},0,width,height),"above and to the side");
        require(!hud::Project(camera,{0,0,-10},-5,width,height),"behind camera");
        require(!hud::Project(camera,{0,0.1f,.5f},0,width,height),"near plane");
        require(!hud::Project(camera,{0,std::numeric_limits<float>::quiet_NaN(),10},0,width,height),"nonfinite");
    }
    // Sloping optical axis: the edge intersection has its own depth and X.
    camera.at={0,-.6f,.8f};camera.up={0,.8f,.6f};
    const auto tilt=hud::Project(camera,{4,10,10},-4,800,600);
    require(tilt && std::abs(tilt->x-200.f)<.01f && tilt->y==0,"clip in camera space before divide");
}
void policy(){
    auto config=Json::parse(R"({"format":1,"overhead":"bars","tooltip":"inspect","statuses":true,
        "columns":6,"statusOrder":"source","order":"stage","rows":[
        {"field":"hp","label":"精","color":"red"},{"field":"rage","label":"气","color":"blue"},
        {"field":"mp","label":"神","color":"yellow"}]})");
    auto lock=Json::parse(R"({"resources":{"combat/hud/monsters":"probe"},"settings":{"probe":{}}})");
    auto read=[&](const auto&,const auto&){return config.dump();};
    hud::Subject actor;
    actor.values={hud::Meter{500,999999},hud::Meter{17,100},hud::Meter{0,0}};
    actor.anchor=hud::Anchor{799,0,18};
    const std::array<std::int32_t,6> permanent{5,3,0,-1,31,5};
    const std::array<std::int32_t,3> timed{1,28,3};
    actor.icons=hud::Icons(permanent,timed,hud::IconOrder::Source);
    require(actor.icons==std::vector<int>({5,3,1,28}),"source statuses");
    require(hud::Icons(permanent,timed,hud::IconOrder::TimedFirst)==std::vector<int>({1,28,3,5}),"timed statuses");
    require(hud::Icons(permanent,timed,hud::IconOrder::Ascending)==std::vector<int>({1,3,5,28}),"sorted statuses");
    require(actor.living() && actor.values[2].fraction()==0 &&
            hud::Meter{12,1}.fraction()==1 && hud::Meter{-3,10}.fraction()==0,"meter bounds");
    auto& settings=lock["settings"]["probe"];
    for(int mask=0;mask<4;mask++){
        settings["bars"]=bool(mask&1);settings["inspect"]=bool(mask&2);
        auto panel=hud::Read(lock,read).monsters.value();
        require(panel.overhead==bool(mask&1) && panel.tooltip==bool(mask&2),"independent settings");
        const auto annotation=hud::Annotation(panel,actor);
        auto has=[&](std::string_view s){return annotation.find(s)!=annotation.npos;};
        require(has("name=\"luan\"") && has("name=\"ling2\""),"icons preserved");
        require(has("精：500/999999")==panel.tooltip &&
                has("气：17/100")==panel.tooltip &&
                has("神：0/0")==panel.tooltip,"current / max");
        const auto bound=hud::Position(panel,actor,800,600,1);
        require(bound.left+bound.width<=800 && bound.top>=90 && bound.width==139,"reserve turn order and digits");
        auto damaged=actor;damaged.values[0].value=1;
        require(hud::Position(panel,damaged,800,600,1).left==bound.left,"anchored on maximum");
    }
    auto other=actor;other.slot=1;other.anchor->depth=1;other.values[0].value=2;
    std::vector<hud::Subject> list{actor,other};
    hud::Sort(list,hud::Order::NearFirst);require(list.front().slot==1,"near");
    hud::Sort(list,hud::Order::FarFirst);require(list.front().slot==0,"far");
    hud::Sort(list,hud::Order::LowHealth);require(list.front().slot==1,"health");
    other.values[0].value=0;require(!other.living(),"inactive");
    for(const auto& field:{"columns","format","statusOrder","overhead","order","target"}){
        auto bad=config;bad[field]=0;
        reject([&]{hud::Read(lock,[&](const auto&,const auto&){return bad.dump();});});
    }
    config["rows"][1]["field"]="hp";reject([&]{hud::Read(lock,read);});
    config["rows"][1]["field"]="rage";config["rows"][0]["label"]="<br/>";
    reject([&]{hud::Read(lock,read);});
    lock["resources"].clear();require(hud::Read(lock,read).empty(),"unload");
}
}
int main(){
    try{
        projection();policy();
        std::cout<<"PASS battle projection, status sources, ordering and settings\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
