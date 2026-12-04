#include "core/effects/effect_dialog.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Random final:ParticleRandom {unsigned state=1;unsigned Time()override{return 1;}void Seed(unsigned v)override{state=v;}int Next15()override{state=state*214013+2531011;return (state>>16)&32767;}};
}
int main(int argc,char** argv)try{
 Check(argc==3,"usage: effect-instances original-gamedata fresh-output");
 const std::filesystem::path data=argv[1],out=argv[2];Check(std::filesystem::create_directory(out),"fresh output required");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader read=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};
 EffectDocuments documents(read);EffectTextures textures(read);const auto plan=ReadEffectPlan(*documents.Load("H_080"));
 Check(plan.object_ids.size()==4&&plan.task_ids.size()==8,"original H_080 layout changed");
 Check(plan.object_ids[0]==plan.object_ids[1]&&plan.object_ids[2]==plan.object_ids[3],"original duplicate names missing");
 Random random;ParticleCounts particles;EffectObjectCounts counts;EffectRangeRandom ranges(1);
 {
  EffectDialog dialog(plan,textures,random,particles,counts,nullptr,&ranges);
  const auto& sequence=dialog.Sequence();
  for(unsigned cycle=0;cycle<2;++cycle){
   Check(dialog.Prepare()&&dialog.QueuedObjects()==4,"duplicate records failed activation");
   for(unsigned i=0;i<4;++i){Check(sequence.Strip(i)!=nullptr,"original H_080 Strip missing");for(unsigned j=0;j<i;++j)Check(sequence.Strip(i)!=sequence.Strip(j),"template instances aliased");}
   Check(dialog.BeginWaiting(),"duplicate task binding failed");
   std::ofstream trace(out/("cycle-"+std::to_string(cycle)+".jsonl"));
   for(unsigned frame=0;frame<120;++frame){dialog.AdvanceTasks(1.f/60);dialog.AdvanceObjects(1.f/60);sequence.WriteReport(trace,false);trace<<'\n';}
   // Task0 shows object0 permanently, while task1+color/scale affect object1.
   Check(sequence.Strip(0)->Color()!=sequence.Strip(1)->Color(),"distinct task targets did not retain independent colors");
   dialog.Reset();Check(!dialog.HasTasks()&&dialog.QueuedObjects()==0,"duplicate instance reset left tasks/queue");dialog.ReturnToCache();
  }
 }
 Check(counts.cylinders==0&&particles.instances==0,"duplicate instance teardown leaked");
 std::ofstream(out/"result.json")<<"{\"effect\":\"H_080\",\"instances\":4,\"templates\":2,\"cycles\":2,\"updates_per_cycle\":120,\"scope\":\"original asset/shared lifecycle, not PC frame parity or battle acceptance\"}";
 std::cout<<"H_080 duplicate template instances, independent tasks, reset/cache and teardown passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
