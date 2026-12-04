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
 Check(argc==2,"usage: stunt404-original ORIGINAL-gamedata");const std::filesystem::path data=argv[1];ArenaSource source(data);
 std::ifstream input(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);Check(bool(input),"effect archive missing");PackageReader package(input);
 const EffectMemberReader read=[&](auto name)->std::optional<std::vector<std::uint8_t>>{return package.ReadIfPresent(name);};EffectDocuments documents(read);EffectTextures textures(read);
 Next next;SoundServices samples(next,1,[&](auto name){return ReadOriginalSound(data,name);});Sound3dServices spatial(2,[&](auto name){return ReadOriginalSound(data,name);});EffectAudio audio(samples,&spatial);
 Random random;ParticleCounts particles;EffectObjectCounts objects;EffectPlayback effects([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects,&audio);
 RenderCamera camera;camera.eye={0,50,-250};camera.farPlane=10000;effects.SetSceneCamera(camera);
 unsigned messages{},ends{},frame{};EffectPlayback::Handle handle{};effects.BindMessageListener(&messages,[&](auto h,std::string_view text){if(h.id==handle.id&&text=="ATK")++messages;});effects.BindFinishListener(&ends,[&](auto h,std::int32_t){if(h.id==handle.id)++ends;});
 const auto issue=effects.SupportIssue("H_404_X01");if(!issue.empty())throw std::runtime_error("H_404_X01 unsupported: "+issue);
 handle=effects.CreateUnpausedAt("H_404_X01",{0,1,1},1,false);Check(effects.Contains(handle)&&effects.BeginWaiting(handle),"original effect start");
 unsigned sound2d{},sound3d{};for(;frame<1800&&effects.Contains(handle);++frame){effects.Advance(1.f/60.f);while(auto c=samples.TakeCommand())if(c->kind==SoundCommandKind::play)++sound2d;while(auto c=spatial.TakeCommand())if(c->kind==Sound3dCommandKind::play)++sound3d;}
 Check(!effects.Contains(handle)&&ends==1,"H_404_X01 did not retire");effects.Clear();
 Check(messages>0,"H_404_X01 ATK message was not delivered");
 std::cout<<"404 X01 effect_frames="<<frame<<" effect_ATK="<<messages<<" audio2d="<<sound2d<<" audio3d="<<sound3d<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
