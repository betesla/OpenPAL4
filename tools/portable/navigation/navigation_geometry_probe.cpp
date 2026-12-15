// Read-only diagnostic geometry. Never consumed as a runtime asset/cache.
#include "core/scene/arena_source.h"
#include "core/resources/dff_collision.h"
#include "wall_collision_replay.h"
#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Write(std::ostream& out,const std::vector<pal4::portable::CollisionTriangle>& triangles){
    out<<'[';bool first=true;
    for(const auto& triangle:triangles){
        if(!first)out<<',';
        first=false;
        out<<"{\"atomic\":"<<triangle.atomic<<",\"triangle\":"<<triangle.triangle
            <<",\"material\":"<<triangle.material<<",\"point_words\":[";
        for(unsigned i=0;i<3;++i){if(i)out<<',';out<<'[';
            for(unsigned c=0;c<3;++c){if(c)out<<',';out<<std::bit_cast<std::uint32_t>(triangle.points[i][c]);}out<<']';}
        out<<"]}";
    }
    out<<']';
}
void WriteEvent(pal4::portable::ArenaSource& source,const std::filesystem::path& directory,
                std::string_view world,std::string_view scene,std::string_view name){
    using namespace pal4::portable;
    const auto member=std::string(world)+"\\"+std::string(scene)+"\\"+std::string(scene)+".evf";
    const auto floor_member=std::string(world)+"\\"+std::string(scene)+"\\"+std::string(scene)+"_floor.dff";
    auto floor_bytes=source.ReadSceneMember(floor_member);Check(bool(floor_bytes),"original floor DFF member absent");
    std::ofstream floor(directory/"original-floor.dff",std::ios::binary);
    floor.write(reinterpret_cast<const char*>(floor_bytes->data()),static_cast<std::streamsize>(floor_bytes->size()));
    Check(bool(floor),"original floor DFF export failed");
    auto bytes=source.ReadSceneMember(member);Check(bool(bytes),"original EVF member absent");
    const std::string payload(reinterpret_cast<const char*>(bytes->data()),bytes->size());
    std::istringstream input(payload,std::ios::in|std::ios::binary);
    const auto events=ReadSceneEvents(input);
    const auto found=std::find_if(events.begin(),events.end(),[&](const auto& event){return event.name==name;});
    Check(found!=events.end(),"requested original EVF name is absent");
    Check(!found->clump.empty()&&!found->normalized_clump.empty(),"requested original EVF has no collision DFF");
    const auto index=static_cast<std::size_t>(found-events.begin());
    const auto stem="event-"+std::to_string(index);
    std::ofstream evf(directory/"original.evf",std::ios::binary);
    evf.write(reinterpret_cast<const char*>(bytes->data()),static_cast<std::streamsize>(bytes->size()));
    Check(bool(evf),"original EVF export failed");
    std::ofstream clump(directory/(stem+"-embedded.dff"),std::ios::binary);
    clump.write(reinterpret_cast<const char*>(found->clump.data()),static_cast<std::streamsize>(found->clump.size()));
    Check(bool(clump),"embedded EVF DFF export failed");
    std::ofstream normalized(directory/(stem+"-normalized.dff"),std::ios::binary);
    normalized.write(reinterpret_cast<const char*>(found->normalized_clump.data()),static_cast<std::streamsize>(found->normalized_clump.size()));
    Check(bool(normalized),"normalized EVF DFF export failed");
    const auto collision=ReadDffEventCollision(found->normalized_clump);
    std::vector<CollisionTriangle> triangles;
    for(const auto& atomic:collision.atomics)triangles.insert(triangles.end(),atomic.triangles.begin(),atomic.triangles.end());
    std::ofstream report(directory/(stem+"-collision.json"));
    report<<"{\"scope\":\"original packed EVF record and embedded DFF collision; read-only planning data\",\"floor_member\":"<<std::quoted(floor_member)
          <<",\"floor_bytes\":"<<floor_bytes->size()<<",\"member\":"<<std::quoted(member)
          <<",\"event_index\":"<<index<<",\"name\":"<<std::quoted(found->name)<<",\"script\":"<<std::quoted(found->script)
          <<",\"effect_type\":"<<found->effect_type<<",\"shape\":"<<found->shape<<",\"embedded_dff_bytes\":"<<found->clump.size()
          <<",\"normalized_dff_bytes\":"<<found->normalized_clump.size()<<",\"atomics\":"<<collision.atomics.size()<<",\"properties\":[";
    for(std::size_t i=0;i<found->properties.size();++i){if(i)report<<',';report<<'[';for(unsigned j=0;j<20;++j){if(j)report<<',';report<<found->properties[i][j];}report<<']';}
    report<<"],\"triangles\":";Write(report,triangles);report<<"}\n";
    Check(bool(report),"event collision report write failed");
}
}
int main(int argc,char** argv)try{
    const bool event_mode=argc==7&&std::string_view(argv[5])=="--event";
    Check(argc==5||(argc==6&&std::string_view(argv[5])!="--event")||event_mode,
          "usage: navigation-geometry-probe GAMEDATA WORLD SCENE NEW_OUTPUT [QUERY_WORDS|--event EVF_NAME]");
    const std::filesystem::path directory=argv[4];
    Check(std::filesystem::create_directory(directory),"fresh geometry output required");
    pal4::portable::ArenaSource source(argv[1]);
    const auto mesh=source.ReadOriginalCollision(argv[2],argv[3]);
    Check(!mesh.floor.empty()&&!mesh.wall.empty(),"original collision geometry absent");
    std::ofstream out(directory/"geometry.json");
    out<<"{\"scope\":\"original CPK diagnostic geometry, not a traversal oracle or runtime cache\",\"floor\":";
    Write(out,mesh.floor);out<<",\"wall\":";Write(out,mesh.wall);out<<"}\n";
    Check(bool(out),"geometry report write failed");
    if(argc==6){
        ReplayWallCollision(mesh,argv[5],directory/"wall-resolution.jsonl");
        const auto member=std::string(argv[2])+"\\"+argv[3]+"\\"+argv[3]+"_wall.dff";
        const auto bytes=source.ReadSceneMember(member);Check(bool(bytes),"original wall bytes absent");
        std::ofstream original(directory/"original-wall.dff",std::ios::binary);
        original.write(reinterpret_cast<const char*>(bytes->data()),bytes->size());Check(bool(original),"original wall export failed");
    }
    if(event_mode)WriteEvent(source,directory,argv[2],argv[3],argv[6]);
    std::ofstream report(directory/"source.json");source.WriteReport(report);Check(bool(report),"source report write failed");
    std::cout<<"floor="<<mesh.floor.size()<<" wall="<<mesh.wall.size()<<'\n';
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
