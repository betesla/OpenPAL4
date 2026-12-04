#include "core/characters/monster_scene_collision.h"
#include "core/characters/monster_scene_graphics.h"
#include "core/characters/monster_scene_resources.h"
#include "core/resources/package.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){try{
    if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
    const std::filesystem::path game=argv[1];std::ifstream file(game/"scenedata.cpk",std::ios::binary);PackageReader package(file);
    const auto bytes=package.Read("M01\\1\\mstInfo.mst");std::istringstream input(std::string(bytes.begin(),bytes.end()));
    const auto records=ReadSceneMonsters(input);Check(records.size()==8,"expected eight M01/1 monsters");
    auto source=std::make_shared<ArenaSource>(game);MonsterSceneResources resources(7,source,records,{});
    auto& actors=resources.Monsters();DistanceOptimization engine;MonsterSceneGraphics graphics(actors,engine);
    unsigned events{};SceneCollision collision([&](auto callback,bool,auto){Check(callback>=0x106d4,"callback identity");++events;});
    std::vector<std::unique_ptr<MonsterSceneCollision>> owners;
    for(std::size_t i=0;i<actors.Size();++i){
        const auto handle=actors.Handle(i);const auto manager=0x10000u+static_cast<std::uint32_t>(i)*0x10000u;
        owners.push_back(std::make_unique<MonsterSceneCollision>(*source,actors,handle,collision,graphics.Distance(handle),manager));
        owners.back()->Register();Check(owners.back()->Registered(),"registration failed");owners.back()->Sync();
        auto pose=actors.MotionTransform(handle);pose.position[0]+=1;actors.SetMotionPosition(handle,pose.position);owners.back()->Sync();
    }
    std::ostringstream active;collision.WriteReport(active);Check(active.str().find("\"shapes\":0")==std::string::npos,"original models had no collision shapes");
    for(auto& owner:owners){owner->Unregister();Check(!owner->Registered(),"unregistration failed");}
    owners.clear();std::ostringstream report;collision.WriteReport(report);
    Check(report.str().find("\"shapes\":0")!=std::string::npos,"collision shapes leaked");
    std::cout<<"M01/1 eight original monster DFFs registered, synced and unregistered; callbacks="<<events<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
