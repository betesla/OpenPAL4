#include "core/characters/actor_playback.h"
#include "core/scene/arena_source.h"
#include "core/effects/effect_playback.h"
#include "media/audio/effect_audio.h"
#include "media/audio/sound.h"
#include "media/audio/sound_3d.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Random final:ParticleRandom{std::mt19937 rng;unsigned Time()override{return 1234;}void Seed(unsigned v)override{rng.seed(v);}int Next15()override{return int(rng()&32767);}};
struct Next final:IScriptContextServices{ScriptResponse Invoke(const ScriptRequest&)override{throw std::logic_error("unexpected script call");}};
}
int main(int argc,char** argv)try{
 Check(argc==2,"usage: stunt466-original ORIGINAL-gamedata");const std::filesystem::path data=argv[1];ArenaSource source(data);
 auto actor=source.ReadOriginalActorResource("gamedata\\PALActor\\466\\","466",{},true);
 Check(actor.dff_source && !actor.mesh.vertices.empty(),"original 466 DFF missing");
 unsigned atk{},other{};float atk_time{};
 ActorPlayback animation(actor,"466",[&](std::string_view path)->std::optional<std::vector<std::uint8_t>>{const auto split=path.find_last_of("/\\");Check(split!=path.npos,"invalid actor member");return source.ReadObjectMember("gamedata\\PALActor\\"+std::string(path.substr(0,split))+"\\",path.substr(split+1));},[&](auto event){Check(event.size()==332,"AMF message size");std::string name;for(unsigned i=128;i<192&&event[i]!=std::byte{};++i)name.push_back(char(std::to_integer<unsigned char>(event[i])));if(name=="ATK"){++atk;atk_time=animation.Time();}else ++other;});
 Check(animation.SelectCaseInsensitive("X01"),"original 466 X01 animation missing");animation.SetRestart(false);
 for(unsigned i=0;i<1800&&!animation.Completed();++i)animation.Advance(1.f/60.f);
 Check(animation.Completed()&&atk==1&&other==0,"466 X01 original AMF completion/ATK mismatch");
 std::ifstream input(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);Check(bool(input),"effect archive missing");PackageReader package(input);
 const EffectMemberReader read=[&](auto name)->std::optional<std::vector<std::uint8_t>>{return package.ReadIfPresent(name);};EffectDocuments documents(read);EffectTextures textures(read);
 Next next;SoundServices samples(next,1,[&](auto name){return ReadOriginalSound(data,name);});Sound3dServices spatial(2,[&](auto name){return ReadOriginalSound(data,name);});EffectAudio audio(samples,&spatial);
 Random random;ParticleCounts particles;EffectObjectCounts objects;EffectPlayback effects([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects,&audio);
 RenderCamera camera;camera.eye={0,50,-250};camera.farPlane=10000;effects.SetSceneCamera(camera);
 unsigned messages{},ends{},frame{};EffectPlayback::Handle handle{};effects.BindMessageListener(&messages,[&](auto h,std::string_view text){if(h.id==handle.id&&text=="ATK")++messages;});effects.BindFinishListener(&ends,[&](auto h,std::int32_t){if(h.id==handle.id)++ends;});
 const auto issue=effects.SupportIssue("H_466_X01");if(!issue.empty())throw std::runtime_error("H_466_X01 unsupported: "+issue);
 handle=effects.CreateUnpausedAt("H_466_X01",{0,1,1},1,false);Check(effects.Contains(handle)&&effects.BeginWaiting(handle),"original effect start");
 unsigned sound2d{},sound3d{};for(;frame<1800&&effects.Contains(handle);++frame){effects.Advance(1.f/60.f);while(auto c=samples.TakeCommand())if(c->kind==SoundCommandKind::play)++sound2d;while(auto c=spatial.TakeCommand())if(c->kind==Sound3dCommandKind::play)++sound3d;}
 Check(!effects.Contains(handle)&&ends==1,"H_466_X01 did not retire");effects.Clear();
 std::cout<<"466 X01 ATK_time="<<atk_time<<" effect_frames="<<frame<<" effect_ATK="<<messages<<" audio2d="<<sound2d<<" audio3d="<<sound3d<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
