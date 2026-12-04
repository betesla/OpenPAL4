#include "../../app/sdl/audio_bindings.h"
#include "media/audio/effect_sound.h"
#include "media/audio/effect_audio.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_transform.h"
#include "media/audio/sound.h"
#include "media/audio/sound_3d.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#ifdef PAL4_EFFECT_SOUND_MIXER
#include "core/session/game_session.h"
#include "../../media/audio/audio.h"
#include <SDL.h>
#endif
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
template<class F>void Reject(F f){bool rejected{};try{f();}catch(const std::exception&){rejected=true;}Check(rejected,"invalid sound dependency/facet accepted");}
struct Next final:IScriptContextServices {ScriptResponse Invoke(const ScriptRequest&)override{throw std::logic_error("unexpected script call in effect sound test");}};
struct Random final:ParticleRandom {unsigned value=1;unsigned Time()override{return 1;}void Seed(unsigned n)override{value=n;}int Next15()override{value=value*214013+2531011;return int((value>>16)&32767);}};
std::vector<std::uint8_t> Wave(){std::vector<std::uint8_t> b;auto tag=[&](std::string_view s){b.insert(b.end(),s.begin(),s.end());};auto word=[&](unsigned v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(8*i)));};tag("RIFF");word(40,4);tag("WAVEfmt ");word(16,4);word(1,2);word(1,2);word(22050,4);word(44100,4);word(2,2);word(16,2);tag("data");word(4,4);word(0,4);return b;}
BinaryXmlNode Fixture(bool spatial=false){BinaryXmlNode n;n.name="Sound3DObject";n.attributes={{"Attr_Class_Name",3,n.name},{"Attr_Sound3D_2D",1,std::int32_t(spatial)},{"Attr_Sound3D_SoundFile",3,std::string("WE050.wav")},{"Attr_Sound3D_SoundPos_x",2,4.f}};return n;}
#ifndef PAL4_MIXER_LIFECYCLE_ONLY
void Synthetic(){
 Next next;const auto wave=Wave();SoundServices samples(next,9,[&](auto p){Check(p=="gamedata\\PALSound\\WE050.wav","sound path changed");return wave;});EffectAudio audio(samples);unsigned count{};
 {
  EffectSound sound(Fixture(),count,&audio);Check(count==1,"sound instance count missing");sound.PlaySound(true);
  auto c=samples.TakeCommand();Check(c&&c->kind==SoundCommandKind::play&&c->loops==1&&c->bytes==wave,"ordinary sample route/once differs");
  const auto raw=c->handle;Check(samples.SampleExists(raw),"real sample owner missing");
  sound.StopSound();c=samples.TakeCommand();Check(c&&c->kind==SoundCommandKind::stop&&c->handle==raw&&!samples.SampleExists(raw),"stop before platform start leaked queued sample");
  sound.Reset();sound.PlaySound(false);c=samples.TakeCommand();Check(c&&c->loops==0,"sound loop mode changed");
  Check(samples.Event(9,c->handle,"prepared")&&samples.Event(9,c->handle,"started"),"sample event owner missing");
  sound.StopSound();Check(samples.TakeCommand()->kind==SoundCommandKind::stop,"real stop command missing");
  auto parent=IdentityEffectMatrix();parent[12]=20;sound.SetParentTransform(parent);Check(sound.Transform()[12]==24,"sound attachment lost local position");
 }
 Check(count==0,"sound frame/count teardown leaked");
 {EffectSound spatial(Fixture(true),count,&audio);Reject([&]{spatial.PlaySound(true);});}Check(count==0,"missing spatial consumer rollback leaked");
 {EffectSound unbound(Fixture(),count,nullptr);Reject([&]{unbound.PlaySound(true);});}
 Sound3dServices spatial(10,[&](auto){return wave;});EffectAudio spatial_audio(samples,&spatial);
 {EffectSound sound(Fixture(true),count,&spatial_audio);sound.PlaySound(true);auto c=spatial.TakeCommand();Check(c&&c->position==std::array<float,3>{4,0,0}&&c->loops==1&&c->max_distance==600&&c->min_distance==300,"original spatial branch changed");sound.StopSound();Check(spatial.TakeCommand()->kind==Sound3dCommandKind::stop,"spatial stop missing");}
 Check(count==0,"spatial sound instance leak");
}
#endif
#ifdef PAL4_EFFECT_SOUND_MIXER
void MixerLifecycle(){
 Next next;const auto wave=Wave();ChapterHost host;host.media_generation=9;
 const auto make_owner=[&]{return std::make_unique<SoundServices>(next,host.media_generation,[&](auto){return wave;});};
 host.sound_services=make_owner();pal4::sdl_game::Audio output(pal4::sdl_game::MakeAudioBindings(host));
 const auto play=[&](unsigned repeats){auto& owner=*host.sound_services;const auto h=owner.PlayEffectSample("gamedata\\PALSound\\WA05.wav",repeats!=0);auto c=owner.TakeCommand();Check(c&&c->handle==h,"missing mixer play");output.PlaySound(*c);return h;};
 const auto natural=play(1);const auto deadline=SDL_GetTicks64()+2000;
 while(host.sound_services->SampleExists(natural)&&SDL_GetTicks64()<deadline){SDL_Delay(5);output.Poll();}
 Check(!host.sound_services->SampleExists(natural),"natural mixer completion missing");
 std::ostringstream report;host.sound_services->WriteReport(report);Check(report.str().find("\"phase\":\"completed\"")!=std::string::npos,"natural completion was not delivered");
 const auto stopped=play(1);host.sound_services->StopSample(stopped);SDL_Delay(100);output.Poll();
 auto stop=host.sound_services->TakeCommand();Check(stop&&stop->kind==SoundCommandKind::stop&&stop->handle==stopped,"synchronous stop lost command");output.StopSound(stop->handle);
 report.str("");report.clear();host.sound_services->WriteReport(report);Check(report.str().find("\"phase\":\"stopped\"")!=std::string::npos,"stop was replaced by completion");
 ++host.media_generation;host.sound_services=make_owner();
 const auto old1=play(0),old2=play(0);Check(old1==1&&old1!=old2,"concurrent old handles collide");
 ++host.media_generation;host.sound_services=make_owner();const auto reused=host.sound_services->PlayEffectSample("gamedata\\PALSound\\WA05.wav",false);auto command=host.sound_services->TakeCommand();
 Check(reused==1&&command,"new owner did not reuse handle");output.Poll();Check(host.sound_services->SampleExists(reused),"old owner retired new sample");
 output.PlaySound(*command);output.Poll();Check(host.sound_services->SamplePlaying(reused),"new owner playback lost");
 host.sound_services->StopSample(reused);output.Poll();Check(!host.sound_services->SampleExists(reused),"new owner stop lost");
}
#endif
#ifndef PAL4_MIXER_LIFECYCLE_ONLY
void Original(const std::filesystem::path& data,const std::filesystem::path& out){
 Check(std::filesystem::create_directory(out),"fresh sound evidence required");std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader reader=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};EffectDocuments documents(reader);EffectTextures textures(reader);const auto plan=ReadEffectPlan(*documents.Load("H_081"));
 Next next;
#ifdef PAL4_EFFECT_SOUND_MIXER
 ChapterHost host;host.media_generation=11;host.trace.open(out/"mixer.log");host.sound_services=std::make_unique<SoundServices>(next,11,[&](auto p){return ReadOriginalSound(data,p);});auto& samples=*host.sound_services;pal4::sdl_game::Audio output(pal4::sdl_game::MakeAudioBindings(host));
#else
 SoundServices samples(next,11,[&](auto p){return ReadOriginalSound(data,p);});
#endif
 EffectAudio audio(samples);ParticleCounts particles;EffectObjectCounts counts;Random random;unsigned sounds{},stops{},frames{},sample{};
 {
  EffectPlayback preflight([&](std::string_view){return plan;},textures,random,particles,counts,&audio);Check(preflight.SupportIssue("H_081").empty(),"full H_081 preflight rejected");
  EffectSequence sequence(plan,textures,random,particles,counts,false,&audio);RenderCamera camera;camera.eye={0,0,-20};sequence.SetSceneCamera(camera);sequence.Restart();
  for(;frames<1200&&!sequence.TasksFinished();++frames){sequence.Advance(1.f/60);
   while(auto c=samples.TakeCommand()){
    if(c->kind==SoundCommandKind::play){Check(c->member=="WE050.wav"&&c->loops==1,"original PlaySound3DTask changed member/loop");const auto wave=InspectWave(c->bytes);std::ofstream(out/"sample.json")<<"{\"member\":\"WE050.wav\",\"loops\":1,\"bytes\":"<<c->bytes.size()<<",\"codec\":"<<wave.codec<<",\"channels\":"<<wave.channels<<",\"sample_rate\":"<<wave.sample_rate<<"}";sample=c->handle;++sounds;
#ifdef PAL4_EFFECT_SOUND_MIXER
     output.PlaySound(*c);
#endif
    }else{++stops;
#ifdef PAL4_EFFECT_SOUND_MIXER
     output.StopSound(c->handle);
#endif
    }
   }
#ifdef PAL4_EFFECT_SOUND_MIXER
   output.Poll();
#endif
  }
  Check(sequence.TasksFinished()&&sounds==1,"original H_081 tasks did not finish with exactly one real sample");
  {std::ofstream report(out/"sequence.json");sequence.WriteReport(report,false);}
#ifdef PAL4_EFFECT_SOUND_MIXER
  const auto deadline=SDL_GetTicks64()+15000;
  while(samples.SampleExists(sample)&&SDL_GetTicks64()<deadline){output.Poll();SDL_Delay(5);}
  Check(!samples.SampleExists(sample),"actual PCM playback did not complete");
#endif
  sequence.Stop();
 }
 Check(counts.cylinders==0&&particles.instances==0,"full H_081 owner lifecycle leaked");
 std::ofstream report(out/"result.json");report<<"{\"full_original_H_081_tasks\":true,\"frames\":"<<frames<<",\"sample_requests\":"<<sounds<<",\"stop_requests\":"<<stops<<",\"real_PCM_consumer\":"
#ifdef PAL4_EFFECT_SOUND_MIXER
 <<"true"
#else
 <<"false"
#endif
 <<",\"scope\":\"isolated actual effect/task/resource composition; not normal chapter or battle acceptance\"}";
 {std::ofstream sound(out/"sound-report.json");samples.WriteReport(sound);}
 std::cout<<"original H_081 all objects/tasks passed; sample_requests="<<sounds<<" frames="<<frames<<'\n';
}
#endif
}
int main(int argc,char** argv)try{
#ifndef PAL4_MIXER_LIFECYCLE_ONLY
 Synthetic();
#endif
#ifdef PAL4_EFFECT_SOUND_MIXER
 MixerLifecycle();
#endif
#ifndef PAL4_MIXER_LIFECYCLE_ONLY
 if(argc==3)Original(argv[1],argv[2]);else Check(argc==1,"usage: effect-sound [original-gamedata fresh-output]");
#endif
 std::cout<<"effect sound original task/audio ownership contract passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
