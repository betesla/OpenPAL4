#include "wall_collision_replay.h"
#include "core/scene/scene_collision.h"
#include <bit>
#include <fstream>
#include <sstream>
#include <stdexcept>
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Query {std::array<float,4> upper{},lower{};pal4::portable::Point3 delta{};};
template<class T>void Words(std::ostream& out,const T& values){
    out<<'[';bool first=true;
    for(float value:values){if(!first)out<<',';first=false;out<<std::bit_cast<std::uint32_t>(value);}out<<']';
}
void Run(std::ostream& out,pal4::portable::SceneCollision& collision,const Query& query){
    auto upper=query.upper,lower=query.lower;auto delta=query.delta;
    collision.Resolve(upper,lower,delta);
    out<<"{\"upper\":";Words(out,upper);out<<",\"lower\":";Words(out,lower);
    out<<",\"delta\":";Words(out,delta);out<<'}';
}
}
void ReplayWallCollision(const pal4::portable::CollisionMesh& mesh,
                         const std::filesystem::path& queries,
                         const std::filesystem::path& output){
    using namespace pal4::portable;
    std::ifstream input(queries);Check(bool(input),"wall query input unavailable");
    std::vector<Query> records;std::string line;
    while(std::getline(input,line)){
        if(line.empty())continue;
        std::istringstream row(line);std::array<std::uint32_t,11> words{};
        for(auto& word:words)Check(bool(row>>word),"wall query requires eleven float words");
        std::string extra;Check(!(row>>extra)&&records.size()<4096,"extra or unbounded wall query input");
        Query q;for(unsigned i=0;i<4;++i){q.upper[i]=std::bit_cast<float>(words[i]);q.lower[i]=std::bit_cast<float>(words[4+i]);}
        for(unsigned i=0;i<3;++i)q.delta[i]=std::bit_cast<float>(words[8+i]);
        records.push_back(q);
    }
    Check(input.eof()&&!records.empty(),"empty or unreadable wall query input");
    std::vector<std::span<const CollisionTriangle>> groups;
    SceneCollision all;
    for(std::size_t first=0;first<mesh.wall.size();){
        auto end=first+1;while(end<mesh.wall.size()&&mesh.wall[end].atomic==mesh.wall[first].atomic)++end;
        groups.push_back(std::span(mesh.wall).subspan(first,end-first));
        all.Add(CollisionGroup::wall,groups.back());first=end;
    }
    std::ofstream out(output);Check(bool(out),"wall replay output unavailable");
    for(std::size_t i=0;i<records.size();++i){
        const auto& query=records[i];out<<"{\"query\":"<<i<<",\"input_delta\":";Words(out,query.delta);
        out<<",\"all_static_walls\":";Run(out,all,query);out<<",\"individual_atomics\":[";
        for(std::size_t a=0;a<groups.size();++a){
            if(a)out<<',';
            SceneCollision isolated;isolated.Add(CollisionGroup::wall,groups[a]);
            out<<"{\"atomic\":"<<groups[a][0].atomic<<",\"triangles\":"<<groups[a].size()<<",\"result\":";
            Run(out,isolated,query);out<<'}';
        }
        out<<"]}\n";
    }
    Check(bool(out),"wall replay output failed");
}
