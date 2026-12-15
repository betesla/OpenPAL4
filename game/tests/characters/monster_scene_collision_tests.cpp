#include "core/characters/monster_scene_collision.h"
#include "core/characters/monster_scene_graphics.h"
#include "core/characters/monster_scene_resources.h"
#include "core/resources/package.h"
#include "core/resources/dff_collision.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){try{
    if(argc!=2 && argc!=3)throw std::invalid_argument("expected original gamedata directory [--m18]");
    const bool m18=argc==3 && std::string_view(argv[2])=="--m18";
    if(argc==3 && !m18)throw std::invalid_argument("unknown monster fixture");
    const std::filesystem::path game=argv[1];std::ifstream file(game/"scenedata.cpk",std::ios::binary);PackageReader package(file);
    const auto bytes=package.Read(m18?"M18\\1\\mstInfo.mst":"M01\\1\\mstInfo.mst");std::istringstream input(std::string(bytes.begin(),bytes.end()));
    auto records=ReadSceneMonsters(input);
    if(m18){
        std::vector<SceneMonster> selected;
        for(const auto& record:records){
            if(record.resource!="489Z" && record.resource!="488Z" && record.resource!="490Z")continue;
            if(std::none_of(selected.begin(),selected.end(),[&](const auto& v){return v.resource==record.resource;}))selected.push_back(record);
        }
        Check(selected.size()==3,"M18 original monster resource representatives missing");records=std::move(selected);
    }else Check(records.size()==8,"expected eight M01/1 monsters");
    auto source=std::make_shared<ArenaSource>(game);
    if(m18){
        for(const auto* name:{"489Z","488Z","490Z"}){
            const auto dff=source->ReadObjectMember("gamedata\\PALActor\\"+std::string(name)+"\\",std::string(name)+".dff");
            Check(dff.has_value(),"M18 original monster DFF missing");
            if(std::string_view(name)=="489Z"){
                bool rejected=false;try{(void)ReadDffObjectCollision(*dff);}catch(const std::exception&){rejected=true;}
                Check(rejected,"generic collision must still reject multi-morph skin");
            }
            const auto geometry=ReadDffObjectCollision(*dff,true,ObjectMorphPolicy::base_target);
            const auto expected=std::string_view(name)=="489Z"?10u:std::string_view(name)=="488Z"?11u:0u;
            Check(!geometry.atomics.empty()&&(!expected||geometry.atomics.size()==expected),"M18 original Atomic count differs");
            std::size_t triangles{};
            for(const auto& atomic:geometry.atomics){
                triangles+=atomic.triangles.size();
                Check(atomic.source&&atomic.source->geometry,"M18 original collision source missing");
                if(expected)Check(atomic.source->geometry->morph_target_count==61,"M18 multi-morph metadata differs");
            }
            Check(triangles>0,"M18 original monster collision is empty");
        }
    }
    MonsterSceneResources resources(7,source,records,{});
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
    std::cout<<(m18?"M18/1 three":"M01/1 eight")<<" original monster DFFs registered, synced and unregistered; callbacks="<<events<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
