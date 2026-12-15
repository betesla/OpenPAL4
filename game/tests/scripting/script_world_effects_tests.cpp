#include "core/scripting/script_world_effects.h"
#include "core/session/game_services.h"
#include "core/effects/effect_nested.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cmath>
#include <map>
#include <sstream>
using namespace pal4::portable;
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void ObserveTombBillboardTracks(const EffectDialog& dialog,const std::string& path,
    std::map<std::string,Point3>& previous,bool& moved) {
 const auto& seq=dialog.Sequence();
 for(std::size_t i=0;i<seq.ObjectCount();++i){
  const auto key=path+"/"+std::to_string(i);
  if(const auto* nested=seq.Nested(i))
   if(const auto* child=nested->Child())ObserveTombBillboardTracks(*child,key,previous,moved);
  const auto* billboard=seq.Billboard(i);
  if(!billboard||seq.ObjectName(i)!="ggb"||!billboard->Visible())continue;
  const auto point=billboard->Position();
  for(float v:point)Check(std::isfinite(v),"original tomb billboard track returned non-finite coordinates");
  const auto [it,inserted]=previous.try_emplace(key,point);
  if(!inserted&&it->second!=point)moved=true;
 }
}
struct Random final:ParticleRandom {unsigned state=1;unsigned Time()override{return 1;}void Seed(unsigned v)override{state=v;}int Next15()override{state=state*214013+2531011;return (state>>16)&32767;}};
}
int main(int argc,char** argv)try{
 Check(argc==3||argc==4,"usage: script-world-effects original-gamedata fresh-output [effect-to-probe]");const std::filesystem::path data=argv[1],out=argv[2];Check(std::filesystem::create_directory(out),"fresh output required");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader read=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};
 EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts particles;EffectObjectCounts counts;EffectRangeRandom ranges(1);unsigned loads{},lookups{},frames{},npc_lookups{};Point3 player{14,24,34};
 {const auto original=documents.Load("HW_TH03.1");Check(original->member=="script\\HW_TH03.1.eft","original dotted effect member changed");std::ofstream report(out/"HW_TH03.1.json");WriteEffectDocumentReport(report,*original);}
 {
  EffectPlayback playback([&](auto name){++loads;return ReadEffectPlan(*documents.Load(name));},textures,random,particles,counts,nullptr,&ranges);
  ScriptEffectPlayerLookup lookup=[&](int index)->std::optional<ScriptEffectPlayer>{++lookups;if(index!=1)return {};return ScriptEffectPlayer{0x8000,player};};
  std::ostringstream log;GameServices services(log);services.effect_on_player=[&](auto name,auto repeat,auto index){CreateScriptEffectOnPlayer(playback,lookup,name,repeat,index);};
  const ScriptCall invalid{139,10400,{std::string("H_078"),std::int32_t(1),std::int32_t(9)}};
  (void)services.Invoke({{},invalid});Check(lookups==1&&loads==0&&playback.ActiveCount()==0,"invalid actor created or loaded effect");
  const ScriptCall valid{139,10400,{std::string(argc==4?argv[3]:"H_078"),std::int32_t(1),std::int32_t(1)}};
  (void)services.Invoke({{},valid});Check(playback.ActiveCount()==1&&lookups==2,"temporary handle reset stopped active effect");
  playback.Visit([&](unsigned,const EffectDialog& d){Check(d.Waiting(),"original script creation did not start task waiting");const auto& m=d.WorldTransform();Check(m[12]==14&&m[13]==24&&m[14]==34,"actor position not used during creation");});
  player={99,199,299};RenderCamera camera;camera.eye={0,0,-20};playback.SetSceneCamera(camera);
  for(;frames<300&&playback.ActiveCount();++frames){playback.Advance(1.f/60);playback.Visit([&](unsigned,const EffectDialog& d){const auto& m=d.WorldTransform();Check(m[12]==14&&m[13]==24&&m[14]==34,"script effect incorrectly follows actor movement");});}
  Check(playback.ActiveCount()==0&&playback.CachedCount()==1&&ranges.Draws()==6,"script effect did not naturally retire");
  std::ofstream report(out/"playback.json");playback.WriteReport(report,false);
  playback.Clear();

  const Point3 tomb_position{-978.2f,36.9f,634.6f};
  services.effect_at=[&](auto effect,auto repeat,Point3 position){CreateScriptEffectAt(playback,effect,repeat,position);};
  (void)services.Invoke({{},ScriptCall{138,131000,{std::string("H_190"),std::int32_t(1),
      tomb_position[0],tomb_position[1],tomb_position[2]}}});
  Check(playback.ActiveCount("H_190")==1&&lookups==2,"coordinate event failed to create the original tomb effect independently of the player");
  playback.Visit([&](unsigned,const EffectDialog& d){
   const auto& m=d.WorldTransform();Check(d.Waiting()&&Point3{m[12],m[13],m[14]}==tomb_position,
       "service 138 did not start at original tomb coordinates");
  });
  const auto finish_tomb=[&]{
   std::map<std::string,Point3> previous;
   bool moved{};
   for(unsigned tick=0;tick<720&&playback.ActiveCount();++tick){
    playback.Advance(1.f/60);
    playback.Visit([&](unsigned,const EffectDialog& d){ObserveTombBillboardTracks(d,"",previous,moved);});
   }
   Check(moved&&playback.ActiveCount()==0,"original tomb billboard did not follow its track and retire");
   playback.Clear();
  };
  finish_tomb();
  services.effect_on_current_player=[&](auto effect,auto repeat){CreateScriptEffectOnPlayer(playback,lookup,effect,repeat,1);};
  (void)services.Invoke({{},ScriptCall{140,131000,{std::string("H_191"),std::int32_t(1)}}});
  Check(playback.ActiveCount("H_191")==1&&lookups==3,"current-player failure effect did not start");
  finish_tomb();

  Point3 npc_position{5,6,7};
  ScriptEffectNpcLookup npc_lookup=[&](std::string_view npc)->std::optional<Point3>{
   ++npc_lookups;if(npc!="MN004")return {};return npc_position;
  };
  const auto loads_before_npc=loads;
  services.effect_on_npc=[&](auto effect,auto repeat,auto npc){CreateScriptEffectOnNpc(playback,npc_lookup,effect,repeat,npc);};
  const ScriptCall absent{141,10400,{std::string("H_078"),std::int32_t(1),std::string("MN_MISSING")}};
  (void)services.Invoke({{},absent});Check(npc_lookups==1&&loads==loads_before_npc&&playback.ActiveCount()==0,
      "missing NPC effect target must leave effects untouched");
  GameServices unbound(log);bool rejected{};
  try{(void)unbound.Invoke({{},ScriptCall{141,10400,{std::string("H_078"),std::int32_t(1),std::string("MN004")}}});}
  catch(const std::runtime_error&){rejected=true;}
  Check(rejected,"unbound NPC effect owner must fail explicitly");
  (void)services.Invoke({{},ScriptCall{141,10400,{std::string("H_078"),std::int32_t(1),std::string("MN004")}}});
  Check(npc_lookups==2&&playback.ActiveCount()==1&&loads==loads_before_npc+1,"NPC effect callback did not resolve the named target");
  playback.Visit([&](unsigned,const EffectDialog& d){const auto& m=d.WorldTransform();Check(m[12]==5&&m[13]==6&&m[14]==7,"NPC effect ignored its position snapshot");});
  npc_position={50,60,70};
  playback.Visit([&](unsigned,const EffectDialog& d){const auto& m=d.WorldTransform();Check(m[12]==5&&m[13]==6&&m[14]==7,"NPC effect followed movement after creation");});
  playback.Clear();
 }
 Check(counts.cylinders==0&&particles.instances==0,"script effect owner leak");
 std::ofstream(out/"result.json")<<"{\"services\":[138,139,140,141],\"effect\":\"H_078\",\"frames\":"<<frames<<",\"lookups\":"<<lookups<<",\"npc_lookups\":"<<npc_lookups<<",\"scope\":\"original shared callback/asset/lifecycle, not original-PC parity or HW_TH03.1 acceptance\"}";
 std::cout<<"script coordinate, player and NPC effect callbacks, NPC position snapshot and natural retirement passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
