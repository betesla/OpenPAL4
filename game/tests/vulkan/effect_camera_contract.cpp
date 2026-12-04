#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "core/effects/portable_effect_camera_object.h"
#include "core/effects/effect_document.h"
#include "core/effects/effect_playback.h"
#include "core/session/gameplay_crt_random.h"
#include "core/resources/package.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;
namespace {void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}}
int main(int argc,char** argv) try {
    Check(argc==4,"usage: effect-camera-contract VERT_SPV FRAG_SPV GAME_DATA");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct SdlScope {~SdlScope(){SDL_Quit();}} sdl;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("PAL4 Vulkan effect camera",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,
            320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());
    auto host=CreateSdlHost(window.get());auto backend=CreateVulkanBackend(*host,argv[1],argv[2]);
    auto& device=backend->device();RenderCamera camera;camera.nearPlane=1.f;camera.farPlane=10000.f;
    std::string error;Check(device.setCamera(camera,error),error.c_str());
    std::ifstream file(std::filesystem::path(argv[3])/"effect.cpk",std::ios::binary);
    Check(bool(file),"original effect.cpk missing");PackageReader package(file);
    const EffectMemberReader read=[&](std::string_view name){return package.ReadIfPresent(name);};
    EffectDocuments documents(read);EffectTextures textures(read);GameplayCrtRandom random;random.Seed(1u);
    ParticleCounts particles;EffectObjectCounts objects;
    EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects);
    std::uint32_t cameras{};auto factory=backend->createEffectCameraHosts(playback.GroupToken(),cameras);
    Check(bool(factory),"Vulkan effect camera factory missing");playback.BindCameraHosts(*factory);playback.BindArenaMessages();
    const auto issue=playback.SupportIssue("H_082");Check(issue.empty(),issue.c_str());
    auto effect=playback.Create("H_082",1,false);Check(playback.Contains(effect) && cameras>0,"original H_082 did not create camera owners");
    playback.Advance(0.016f);factory->ApplyPendingCameraOverrides(device);
    GpuTestReadback readback(*host);readback.Allocate();
    Check(device.beginFrame({17,34,51,255},error),error.c_str());
    Check(device.endFrame(error),error.c_str());readback.Record();Check(device.present(error),error.c_str());host->WaitIdle();
    Check(!readback.ReadRgb().empty(),"Vulkan camera frame readback missing");
    playback.Release(effect,true);playback.Clear();factory->ApplyPendingCameraOverrides(device);
    Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"effect camera owners did not retire");
    std::cout<<"Vulkan original H_082 camera ownership and GPU frame passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
