#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_group_renderer.h"
#include "media/audio/effect_audio.h"
#include "media/audio/sound.h"
#include "media/audio/sound_3d.h"
#include "core/objects/game_camera.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace pal4::portable;using namespace pal4::vulkan;
namespace {void Check(bool v,const std::string& e){if(!v)throw std::runtime_error(e);}struct R:ParticleRandom{std::mt19937 e;unsigned Time()override{return 1234;}void Seed(unsigned s)override{e.seed(s);}int Next15()override{return int(e()&32767);}};struct Next:IScriptContextServices{ScriptResponse Invoke(const ScriptRequest&)override{throw std::logic_error("unexpected script");}};}
int main(int argc,char** argv)try{
 Check(argc==4,"usage: stunt466-gpu ORIGINAL-gamedata VERT_SPV FRAG_SPV");SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Sdl{~Sdl(){SDL_Quit();}} sdl;
 std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("stunt 466 effect",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);Check(bool(window),SDL_GetError());
 auto host=CreateSdlHost(window.get());auto backend=CreateVulkanBackend(*host,argv[2],argv[3]);auto& device=backend->device();const std::filesystem::path data=argv[1];
 std::ifstream stream(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);Check(bool(stream),"effect archive missing");PackageReader package(stream);const EffectMemberReader read=[&](auto n)->std::optional<std::vector<std::uint8_t>>{return package.ReadIfPresent(n);};EffectDocuments documents(read);EffectTextures textures(read);
 Next next;SoundServices samples(next,1,[&](auto n){return ReadOriginalSound(data,n);});Sound3dServices spatial(2,[&](auto n){return ReadOriginalSound(data,n);});EffectAudio audio(samples,&spatial);R random;ParticleCounts pc;EffectObjectCounts ec;EffectPlayback effects([&](auto n){return ReadEffectPlan(*documents.Load(n));},textures,random,pc,ec,&audio);
 GameCameraSystem camera;camera.SetParameters(0,{0,0,0},{0,0,0},250);const auto pose=camera.RenderPose(4.f/3.f);const auto matrix=camera.Matrix(4.f/3.f);effects.SetSceneCamera(pose);std::string error;Check(device.setCamera(pose,error),error);EffectGroupRenderer renderer(*backend);GpuTestReadback readback(*host);readback.Allocate();
 unsigned messages{};EffectPlayback::Handle h{};effects.BindMessageListener(&messages,[&](auto source,std::string_view message){if(source.id==h.id&&message=="ATK")++messages;});
 const auto issue=effects.SupportIssue("H_466_X01");Check(issue.empty(),"effect preflight: "+issue);h=effects.CreateUnpausedAt("H_466_X01",{0,1,1},1,false);Check(effects.Contains(h)&&effects.BeginWaiting(h),"effect start");
 std::size_t pixels_max{};std::uint64_t triangles{};unsigned captures{};
 for(unsigned frame=0;frame<1800&&effects.Contains(h);++frame){effects.Advance(1.f/60.f);while(samples.TakeCommand()){}while(spatial.TakeCommand()){}if(frame%10||!effects.Contains(h))continue;
  renderer.Prepare(effects,matrix,pose.eye);Check(device.beginFrame({0,0,0,255},error),error);triangles+=renderer.Draw();Check(device.endFrame(error),error);readback.Record();Check(device.present(error),error);host->WaitIdle();const auto image=readback.ReadRgb();pixels_max=std::max(pixels_max,static_cast<std::size_t>(std::count_if(image.begin(),image.end(),[](auto c){return c!=0;})));++captures;
 }
 Check(!effects.Contains(h),"effect did not finish");Check(messages&&captures&&triangles&&pixels_max,"original effect message or Vulkan visible output missing");effects.Clear();std::cout<<"H_466_X01 Vulkan captures="<<captures<<" triangles="<<triangles<<" ATK="<<messages<<" nonzero_channels="<<pixels_max<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
