#include "app/mods/locomotion_plan.h"
#include <filesystem>
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
    using namespace pal4::mods::locomotion;
    if(argc!=2)return 2;
    const std::filesystem::path project(argv[1]);
    auto read=[](auto path){std::ifstream f(path);return Json::parse(f);};
    const auto mod=read(project/"mod.json");
    const auto plan=read(project/mod.at("resources").at(key).get<std::string>());
    Json settings=Json::object();
    for(const auto& [name,value]:mod.at("settings").items())settings[name]=value.at("default");
    const auto p=parse(plan,settings);
    require(p.models.size()==7 && p.find("106J15")==p.find("106") && !p.find("1060"));
    require(p.find("106") && p.find("106")->links.size()==44 && p.find("107") && p.find("107")->links.size()==44);
    auto invalid=[&](Json data,Json config){
        try{pal4::mods::CheckLocomotion(data,config);}catch(const std::exception&){return;}
        throw std::logic_error("accepted invalid locomotion input");
    };
    const auto& rig=*p.find("107");
    require(rig.matchesGeometry({{10922,7579},{10922,8429},{3584,2190}}));
    require(rig.matchesGeometry({{10922,8952},{3074,2538},{5170,4688},{8745,6532},{6656,4630},{8904,5730}}));
    require(!rig.matchesGeometry({{10922,7579},{10922,8429},{6656,4630},{8904,5730}}));
    require(!rig.matchesGeometry({{10922,8952},{3074,2538},{5170,4688},{8745,6532},{6656,4630}}));
    auto copy=plan;
    auto& alt=copy.at("models").at("107").at("alternate");
    alt.erase("geometryVariants");
    const auto legacy=parse(copy,settings);
    require(legacy.find("107")->matchesGeometry({{10922,7579},{10922,8429},{3584,2190}}));
    require(!legacy.find("107")->matchesGeometry({{10922,8952},{3074,2538},{5170,4688},{8745,6532},{6656,4630},{8904,5730}}));
    for(const char* bad:{"[]","[[]]","[[[0,5]]]","[[[1,2],[1,2]]]","[[1,2]]","null"}){
        alt["geometryVariants"]=Json::parse(bad);
        invalid(copy,settings);
    }
    copy=plan;
    copy.at("legs")[0][0]=plan.at("root");
    invalid(copy,settings);
    copy=plan;
    auto& links=copy.at("models").at("106").at("alternate").at("attachments");
    links.at(0).at("parent")=links.at(1).at("slot");
    invalid(copy,settings);
    copy=plan;copy.at("maxStep")=0;
    invalid(copy,settings);
    settings.at("grounding")=101;
    invalid(plan,settings);
    std::cout<<"locomotion plan passed\n";
}
