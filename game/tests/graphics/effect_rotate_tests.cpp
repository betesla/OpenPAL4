#include "core/effects/effect_sequence.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Random final:ParticleRandom {unsigned state=1,draws{};unsigned Time()override{return 1;}void Seed(unsigned v)override{state=v;}int Next15()override{++draws;state=state*214013+2531011;return (state>>16)&32767;}};
}
int main(int argc,char** argv)try{
 Check(argc==3,"usage: effect-rotate original-gamedata fresh-output");const std::filesystem::path data=argv[1],out=argv[2];Check(std::filesystem::create_directory(out),"fresh output required");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader read=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};
 EffectDocuments documents(read);EffectTextures textures(read);const auto outer=ReadEffectPlan(*documents.Load("HW_TH03.1"));const auto& nested=outer.templates.at("rq").children.at(0);
 EffectDocument child;child.name="H_TH03";child.member="HW_TH03.1/rq";const auto bytes=BinaryXmlConfig::Serialize(nested);Check(bytes&&child.xml.Parse(*bytes),"original embedded document copy failed");const auto plan=ReadEffectPlan(child);
 Check(plan.object_ids.size()==10&&plan.task_ids.size()==35,"original H_TH03 dependency counts changed");
 Random random;EffectRangeRandom ranges(1);EffectObjectCounts counts;ParticleCounts particles;unsigned frames{};std::set<float> rotations;bool matrix_changed{};
 {
  EffectSequence sequence(plan,textures,random,particles,counts,false,nullptr,&ranges);RenderCamera camera;camera.eye={0,0,-200};sequence.SetSceneCamera(camera);sequence.Restart();
  const auto it=std::find(plan.object_ids.begin(),plan.object_ids.end(),"yzt_3.1");Check(it!=plan.object_ids.end(),"original rotation target missing");const auto index=it-plan.object_ids.begin();const auto* cylinder=sequence.Cylinder(index);Check(cylinder!=nullptr,"rotation target is not real Cylinder");const auto initial=cylinder->Transform();
  Check(cylinder->TaskFacet(0x1000,"RotateTask")==0x101c&&!cylinder->TaskFacet(0x1000,"StartCameraTask"),"original Cylinder rotation/optional camera facets differ");
  std::ofstream trace(out/"rotation.csv");trace<<"frame,x,y,z,m0,m2,m8,m10\n";
  for(;frames<1200&&!sequence.TasksFinished();++frames){sequence.Advance(1.f/60);const auto r=cylinder->Rotation();const auto& m=cylinder->Transform();rotations.insert(r[1]);matrix_changed|=m!=initial;trace<<frames<<','<<r[0]<<','<<r[1]<<','<<r[2]<<','<<m[0]<<','<<m[2]<<','<<m[8]<<','<<m[10]<<'\n';}
  Check(sequence.TasksFinished()&&rotations.size()>10&&matrix_changed,"original embedded effect did not finish with actual rotation");
  std::ofstream report(out/"sequence.json");sequence.WriteReport(report,false);
 }
 Check(counts.cylinders==0&&particles.instances==0,"rotation composition owner leak");
 std::ofstream(out/"result.json")<<"{\"embedded_effect\":\"H_TH03\",\"objects\":10,\"tasks\":35,\"frames\":"<<frames<<",\"distinct_yaws\":"<<rotations.size()<<",\"crt_draws\":"<<random.draws<<",\"scope\":\"original embedded asset/shared task/actual model transform; outer nested playback and PC parity unverified\"}";
 std::cout<<"original embedded H_TH03 all tasks completed with real Cylinder rotation frames="<<frames<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
