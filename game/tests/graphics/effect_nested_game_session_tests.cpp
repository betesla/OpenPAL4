#include "core/effects/effect_playback.h"
#include "core/effects/effect_nested.h"
#include "core/scripting/script_world_effects.h"
#include "media/audio/effect_audio.h"
#include "media/audio/sound.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Random final:ParticleRandom {unsigned state=1;unsigned Time()override{return 1;}void Seed(unsigned value)override{state=value;}int Next15()override{state=state*214013+2531011;return (state>>16)&32767;}};
struct Next final:IScriptContextServices {ScriptResponse Invoke(const ScriptRequest&)override{throw std::logic_error("unexpected nested-effect script call");}};
}
int main(int argc,char** argv)try{
 Check(argc==3,"usage: nested-chapter-effect original-gamedata fresh-output");const std::filesystem::path data=argv[1],out=argv[2];Check(std::filesystem::create_directory(out),"fresh output required");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader read=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};
 EffectDocuments documents(read);EffectTextures textures(read);Random random;EffectRangeRandom ranges(1);ParticleCounts particles;EffectObjectCounts counts;Next next;
 SoundServices samples(next,11,[&](auto path){return ReadOriginalSound(data,path);});EffectAudio audio(samples);unsigned frames{},nested_frames{},sounds{};std::string final_report;
 const auto original_plan=ReadEffectPlan(*documents.Load("HW_TH03.1"));
 {
  EffectPlan transform;transform.object_ids={"rq"};transform.templates.emplace("rq",original_plan.templates.at("rq"));
  BinaryXmlNode rotate;rotate.name="RotateTask";rotate.attributes={{"Attr_Class_Name",3,rotate.name},{"Attr_Task_Wait_Mode",1,std::int32_t(2)},{"Attr_Task_Expect_Time",2,1.f},{"Attr_Task_Rotate_Result",1,std::int32_t(1)},{"Attr_Task_Rotate_x",2,90.f}};
  BinaryXmlNode position;position.name="PositionTask";position.attributes={{"Attr_Class_Name",3,position.name},{"Attr_Task_Wait_Mode",1,std::int32_t(2)},{"Attr_Task_Expect_Time",2,1.f},{"Attr_Task_Position_Result",1,std::int32_t(1)},{"Attr_Task_Position_x",2,10.f}};
  transform.task_ids={0,0};transform.task_parameters={rotate,position};
  EffectSequence sequence(std::move(transform),textures,random,particles,counts,false,&audio,&ranges);
  sequence.BindParentBytes([](unsigned offset)->std::uint8_t{Check(offset==83||offset==88,"unexpected transform parent flag");return 0;});
  const auto before_rotation=sequence.Nested(0)->Rotation(),before_position=sequence.Nested(0)->Position();
  sequence.BeginTasks(true);for(unsigned frame=0;frame<30;++frame)sequence.AdvanceTasks(1.f/60.f);
  Check(sequence.Nested(0)->Rotation()!=before_rotation && sequence.Nested(0)->Position()!=before_position,"nested EffectObject task facets did not change the actual transform");
  sequence.DestroyTasks();
 }
 Check(counts.cylinders==0&&particles.instances==0,"nested transform task owner leak");
 for(bool missing_child:{true,false}){
  auto broken=original_plan.templates.at("rq");
  if(missing_child)broken.children.clear();else broken.children.front().children.clear();
  bool rejected{};try{EffectNested invalid(broken,textures,random,particles,counts,false,&audio,&ranges);}catch(const std::exception&){rejected=true;}
  Check(rejected&&counts.cylinders==0&&particles.instances==0,"partial nested construction did not reject and balance real instance owners");
 }
 {
  EffectNested probe(original_plan.templates.at("rq"),textures,random,particles,counts,false,&audio,&ranges);
  probe.BindParentBytes([](unsigned offset)->std::uint8_t{Check(offset==83||offset==88,"unexpected parent flag read");return offset==88?1:0;});
  probe.Start(0);Check(probe.Child()&&probe.Child()->RuntimeByte(88)==1,"nested playback copied its own loop instead of the actual parent Dialog flag");
 }
 Check(counts.cylinders==0&&particles.instances==0,"parent-flag probe owner leak");
 {
  EffectPlayback playback([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,counts,&audio,&ranges);playback.BindArenaMessages();
  CreateScriptEffectOnPlayer(playback,[](int index)->std::optional<ScriptEffectPlayer>{if(index!=1)return {};return ScriptEffectPlayer{0x8000,{14,24,34}};},"HW_TH03.1",1,1);
  Check(playback.ActiveCount()==1,"actual chapter effect failed creation");RenderCamera camera;camera.eye={0,0,-200};playback.SetSceneCamera(camera);
  std::ofstream trace(out/"playback.jsonl");
  for(;frames<1200&&playback.ActiveCount();++frames){playback.Advance(1.f/60);bool nested_active{};
   playback.Visit([&](unsigned,const EffectDialog& dialog){const auto& sequence=dialog.Sequence();for(std::size_t i=0;i<sequence.ObjectCount();++i)if(const auto* nested=sequence.Nested(i))if(nested->RenderEnabled())nested_active=true;});nested_frames+=nested_active;
   while(auto command=samples.TakeCommand())if(command->kind==SoundCommandKind::play){Check(command->member=="WE049.wav"&&command->loops==1,"original outer sound member/loop changed");++sounds;}
   playback.WriteReport(trace,false);trace<<'\n';
  }
  Check(playback.ActiveCount()==0&&nested_frames>0&&sounds==1,"actual outer effect did not complete with active child and one sample");
  std::ostringstream report;playback.WriteReport(report,false);final_report=report.str();
  Check(final_report.find("\"message_count\":1")!=std::string::npos&&final_report.find("\"last_message_id\":0")!=std::string::npos&&final_report.find("\"last_message\":\"ATK\"")!=std::string::npos,"original ATK did not reach Arena message receiver exactly once with its registered Dialog ID");
  std::ofstream(out/"playback-final.json")<<final_report;playback.Clear();
 }
 Check(counts.cylinders==0&&particles.instances==0,"nested effect owner leak");
 std::ofstream(out/"result.json")<<"{\"effect\":\"HW_TH03.1\",\"frames\":"<<frames<<",\"nested_active_frames\":"<<nested_frames<<",\"sound_requests\":"<<sounds<<",\"scope\":\"actual original outer/inner effect with Arena message owner; not combat ATK/damage or normal-route acceptance\"}";
 std::cout<<"HW_TH03.1 actual service139/nested tasks/Arena ATK/sample/lifetime passed frames="<<frames<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
