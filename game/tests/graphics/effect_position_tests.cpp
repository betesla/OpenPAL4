#include "core/effects/effect_sequence.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Random final:ParticleRandom {
 unsigned state=1,draws{};unsigned Time()override{return 1;}
 void Seed(unsigned v)override{state=v;}int Next15()override{++draws;state=state*214013+2531011;return (state>>16)&32767;}
};
}
int main(int argc,char** argv)try{
 Check(argc==3,"usage: effect-position original-gamedata fresh-output");
 const std::filesystem::path data=argv[1],out=argv[2];Check(std::filesystem::create_directory(out),"fresh output required");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader read=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};
 EffectDocuments documents(read);EffectTextures textures(read);const auto plan=ReadEffectPlan(*documents.Load("H_078"));
 Check(plan.object_ids.size()==6,"original H_078 object count changed");
 EffectRangeRandom ranges(1);Random random;ParticleCounts particles;EffectObjectCounts counts;unsigned frames{},moving{};
 {
  EffectSequence sequence(plan,textures,random,particles,counts,false,nullptr,&ranges);
  RenderCamera camera;camera.eye={0,0,-20};sequence.SetSceneCamera(camera);sequence.Restart();
  Check(ranges.Draws()==6&&random.draws==0,"Position config must consume six effect-range draws and no CRT draws");
  std::vector<std::array<float,3>> initial(sequence.ObjectCount());
  for(std::size_t i=0;i<sequence.ObjectCount();++i)if(auto b=sequence.Billboard(i))initial[i]=b->Position();
  std::ofstream trace(out/"positions.csv");trace<<"frame,object,x,y,z,model_x,model_y,model_z\n";
  for(;frames<1200&&!sequence.TasksFinished();++frames){sequence.Advance(1.f/60);
   for(std::size_t i=0;i<sequence.ObjectCount();++i)if(auto b=sequence.Billboard(i)){
    Check(b->TaskFacet(0x1000,"PositionTask")==0x1018,"billboard original position slot differs");
    Check(!b->TaskFacet(0x1000,"MoveToTargetTask")&&!b->TaskFacet(0x1000,"LocalModelTask"),"billboard acquired nonexistent facets");
    const auto p=b->Position();const auto& m=b->Transform();
    trace<<frames<<','<<i<<','<<p[0]<<','<<p[1]<<','<<p[2]<<','<<m[12]<<','<<m[13]<<','<<m[14]<<'\n';
    Check(p[0]==m[12]&&p[1]==m[13]&&p[2]==m[14],"position task did not reach real model transform");
   }
  }
  Check(sequence.TasksFinished(),"original H_078 did not naturally complete");
  for(std::size_t i=0;i<sequence.ObjectCount();++i)if(auto b=sequence.Billboard(i))if(b->Position()!=initial[i])++moving;
  Check(moving==2&&ranges.Draws()==6,"both original moving billboards must run without extra random draws");
  std::ofstream report(out/"sequence.json");sequence.WriteReport(report,false);
 }
 Check(counts.cylinders==0&&particles.instances==0,"effect owner leak");
 std::ofstream(out/"random.json")<<[&]{std::ostringstream s;ranges.WriteReport(s);return s.str();}();
 std::ofstream(out/"result.json")<<"{\"effect\":\"H_078\",\"frames\":"<<frames<<",\"moving_billboards\":"<<moving<<",\"scope\":\"original asset and shared task composition; not original-PC numeric parity or chapter acceptance\"}";
 std::cout<<"H_078 PositionTask passed frames="<<frames<<" moving="<<moving<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
