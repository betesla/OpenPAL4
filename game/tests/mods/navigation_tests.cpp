// Standalone contract test. argv = .../tools/mods/library
#include "core/mods/navigation_file.h"
#include "core/mods/navigation_confirmation.h"
#include "core/mods/local_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>

namespace nav=pal4::mods::navigation;
using nav::Document;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static Document read(const std::filesystem::path& file){
    std::ifstream input(file);
    if(!input)throw std::runtime_error(file.string());
    return Document::parse(input);
}
static void path(){
    const nav::Point from{},to{80,0,0};
    using Path=nav::LocalPath;
    Path search(from,to,10);
    std::vector<nav::Point> route;
    auto segment=[](nav::Point a,nav::Point b)->std::optional<nav::Point>{
        if(std::abs(b[1]-a[1])>1)return {};
        if(b[0]>=30 && b[0]<=50 && std::abs(b[2])<25)return {};
        return b;
    };
    auto state=search.tick(segment,route,1);
    check(state==Path::Status::waiting,"search was not incremental");
    for(int i=0;i<80 && state==Path::Status::waiting;++i)state=search.tick(segment,route,10);
    check(state==Path::Status::found && !route.empty() && route.front()==to,"no detour");
    auto last=from;
    float peak=0;
    for(auto it=route.rbegin();it!=route.rend();++it){
        check(segment(last,*it).has_value() && nav::distance(last,*it)<=15.01f,"unsafe edge");
        peak=std::max(peak,std::abs((*it)[2]));last=*it;
    }
    check(peak>=25,"walk passed through wall");
    Path trapped(from,to,10);
    check(trapped.tick([](auto,auto)->std::optional<nav::Point>{return {};},route)==Path::Status::blocked,
          "trapped actor must stop");
}
static void checkPolicies(const std::filesystem::path& root){
    Document lock={{"resources",Document::object()},{"settings",Document::object()}};
    std::map<std::string,Document> data;
    for(const std::string id:{"aither.fox_waypoints","walktools.click_move"}){
        const auto spec=read(root/id/"mod.json");
        for(const auto& [key,setting]:spec.at("settings").items())lock["settings"][id][key]=setting.at("default");
        for(const auto& [key,file]:spec.at("resources").items()){
            lock["resources"][key]=id;
            data[key]=read(root/id/file.get<std::string>());
        }
    }
    auto load=[&]{return nav::Read(lock,[&](auto key,auto){return data.at(key).dump();});};
    const auto p=load();
    check(p.routes.size()==1807 && p.transits.size()==87 && p.click.enabled && p.click.detour &&
          p.click.toggle->text()=="Ctrl+Alt+M" && p.click.tenths==10 && p.open->key=="\x60","defaults");
    bool active=true,unlocked=false;
    unsigned count=0;
    nav::Scene scene{"M01","1",{},0,[&](auto){return active;},[](auto){return false;},
                     [&](auto){return unlocked;},[&](int){return count;}};
    scene.globals[0]=10600;
    const auto first=p.menu(scene);
    check(!first.rows.empty() && p.routes[first.rows.front()].event=="ev_M01_1_7","10600 landing");
    scene.globals[0]=11100;
    check(p.menu(scene).portals && !p.menu(scene,true).rows.empty(),"active local portal");
    active=false;
    check(!p.menu(scene).portals && p.menu(scene,true).rows.empty(),"disabled portal");
    active=true;scene.world="M10";scene.globals[0]=61002;
    auto actions=[&]{
        std::vector<std::string> f;
        for(const auto n:p.menu(scene).rows)if(auto& c=p.routes[n].command;!c.function.empty())f.push_back(c.function);
        return f;
    };
    check(actions()==std::vector<std::string>{"func7002","func2004"},"timer alternatives");
    const auto selected=p.menu(scene);
    std::size_t verified=0;
    for(auto row:selected.rows){
        const auto& r=p.routes[row];
        if(r.command.function.empty())continue;
        ++verified;
        check(nav::needsDecision(scene,r),"command requires confirmation");
        auto proof=nav::Decision::capture(r,row,scene,8,4,62);
        check(!proof.allows(r,row,scene,8,4,62),"undrawn confirmation");
        proof.presented=true;
        check(proof.allows(r,row,scene,8,4,62),"current confirmation");
        check(!proof.allows(r,row+1,scene,8,4,62),"another command");
        check(!proof.allows(r,row,scene,9,4,62),"another arena");
        check(!proof.allows(r,row,scene,8,5,62),"another package generation");
        ++scene.globals[0];check(!proof.allows(r,row,scene,8,4,62),"story changed");--scene.globals[0];
        if(r.command.item){
            ++count;check(!proof.allows(r,row,scene,8,4,62),"inventory changed");--count;
        }
        if(r.command.clearTimer){
            check(!proof.allows(r,row,scene,8,4,61),"timer changed");
            check(!proof.allows(r,row,scene,8,4,{}),"timer unavailable");
        }
    }
    check(verified==2,"unverified trial command");
    scene.room="10";scene.globals[0]=61005;
    check(actions()==std::vector<std::string>{"func7019"},"gem collection");
    count=13;
    check(actions()==std::vector<std::string>{"func2006"},"gem delivery");
    scene.world="M06";scene.room="3A";scene.globals[0]=31100;
    const auto transit=p.menu(scene);
    check(!transit.rows.empty(),"transit not found");
    const auto* edge=p.next(scene,p.routes[transit.rows.front()]);
    check(edge && edge->alternateFunction=="func1005" && edge->function=="func1023","alternate transit");
    scene.world="M01";scene.room="1";scene.globals[0]=90500;
    check(!p.flight(scene,p.routes.front()),"locked map");
    unlocked=true;
    check(p.flight(scene,p.routes.front()),"available map");
    scene.globals[15]=1;
    check(!p.flight(scene,p.routes.front()),"quest conflict should block flight");
    auto& shortcut=lock["settings"]["aither.fox_waypoints"]["open_waypoints"];
    shortcut="";check(!load().open,"empty shortcut");
    auto rejected=[&]{
        try{(void)load();}catch(const std::exception&){return true;}
        return false;
    };
    shortcut="Ctrl+Alt+M";check(rejected(),"shared binding accepted");shortcut="Ctrl+J";
    auto& firstRow=data.at("navigation/waypoints")["routes"][0];
    firstRow["slot"]=48;check(rejected(),"script slot overflow");firstRow["slot"]=0;
    firstRow["at"]={1,2};check(rejected(),"truncated position");
}
int main(int argc,char** argv)try{
    check(argc==2,"pass library path");
    path();checkPolicies(argv[1]);
    std::cout<<"navigation contracts OK\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
