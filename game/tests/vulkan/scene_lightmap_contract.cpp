#include "../../render/vulkan/atomic_submission.h"
#include "../../render/vulkan/librw_vulkan_device.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include "../../render/vulkan/vulkan_scene_renderer.h"
#include "core/scene/bsp_world_source.h"
#include <iostream>
#include <bit>
#include <stdexcept>
using namespace pal4::vulkan;
using namespace pal4::portable;
namespace {void Check(bool ok,const std::string& msg){if(!ok)throw std::runtime_error(msg);}}
int main(int argc,char** argv)try{
    Check(argc==3,"usage: scene-lightmap-contract VERT_SPV FRAG_SPV");SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit{~Quit(){SDL_Quit();}} quit;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("Vulkan lightmap",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());auto host=CreateSdlHost(window.get());auto device=CreateRenderDevice(*host);AtomicRaster raster(*host,*device,argv[1],argv[2]);AtomicSubmission submission(raster,*device);
    struct Engine{~Engine(){if(rw::Engine::state==rw::Engine::Started)rw::Engine::stop();if(rw::Engine::state==rw::Engine::Opened)rw::Engine::close();if(rw::Engine::state==rw::Engine::Initialized)rw::Engine::term();}} engine;
    Check(rw::Engine::init(),"engine init");rw::registerMeshPlugin();rw::registerHAnimPlugin();rw::registerSkinPlugin();rw::registerMatFXPlugin();rw::registerUVAnimPlugin();rw::registerUserDataPlugin();
    auto params=MakeLibrwVulkanOpenParams(submission.Callback());Check(rw::Engine::open(&params),"engine open");Check(rw::Engine::start(),"engine start");
    Scene scene;scene.saturation={.5f,1.f,1.f};scene.brightness=0.f;
    scene.vertices={{{-.15f,-.15f,.2f},{0,0},{.125f,.25f},{1,1,1,1}},{{.15f,-.15f,.2f},{0,0},{.125f,.25f},{1,1,1,1}},{{0,.15f,.2f},{0,0},{.125f,.25f},{1,1,1,1}}};
    scene.draws.push_back({0,3,0,1,{.2f,.2f,.2f,1}});
    Texture diffuse;diffuse.width=diffuse.height=1;diffuse.rgba={255,0,0,255};diffuse.filter=TextureFilter::nearest;
    Texture light;light.width=4;light.height=2;light.rgba={128,128,128,255,255,255,255,255,255,255,255,20,255,255,255,128,
        64,64,64,255,64,64,64,255,64,64,64,255,64,64,64,255};light.filter=TextureFilter::nearest;light.address=TextureAddress::clamp;
    scene.textures.push_back(diffuse);scene.textures.push_back(light);auto renderer=CreateVulkanSceneRenderer();renderer->Build(scene);Check(renderer->stats().lightmap_draws==1,"lightmap material not recorded");
    RenderCamera camera;camera.nearPlane=.1f;camera.farPlane=1.f;camera.viewWindow={1,1};std::string error;Check(device->setCamera(camera,error),error);
    auto target=CreateVulkanRenderTexture(*host,*device,{64,64,RenderTextureFormat::rgba8},error);Check(bool(target),error);
    const auto render=[&](float uvOffset,float alpha=1.f,bool useAppearance=true,SceneCulling culling=SceneCulling::none,float vOffset=0.f){DrawAppearance appearance;appearance.visible=true;appearance.color={1,1,1,alpha};appearance.uv[1][4]=uvOffset;appearance.uv[1][5]=vOffset;
        Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);
        SceneRenderOptions options;options.culling=culling;
        if(useAppearance)renderer->Render(std::span<const DrawAppearance>(&appearance,1),options);else renderer->Render({},options);Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
        auto pixels=target->CapturePixels();const auto i=(32u*64u+32u)*4u;return pixels.rgba[i];};
    const auto defaultColor=render(0,1.f,false);const auto first=render(0);const auto second=render(.25f);const auto clipped=render(.5f);const auto opaque=render(.75f);const auto blended=render(.25f,.5f);
    const auto bottom=render(0,1.f,true,SceneCulling::none,.5f);
    const auto clockwise=render(.25f,1.f,true,SceneCulling::clockwise);
    const auto counterclockwise=render(.25f,1.f,true,SceneCulling::counter_clockwise);
    Check(defaultColor>=60 && defaultColor<=68 && first>=60 && first<=68 && second>=123 && second<=132 && clipped==0 && opaque>=123 && opaque<=132 && blended>=60 && blended<=68 && bottom>=30 && bottom<=34 &&
        clockwise>=123 && clockwise<=132 && counterclockwise==0,"lightmap RGB/UV/scale mismatch: "+std::to_string(defaultColor)+","+std::to_string(first)+","+std::to_string(second)+","+std::to_string(clipped)+","+std::to_string(opaque)+","+std::to_string(blended)+","+std::to_string(bottom)+","+std::to_string(clockwise)+","+std::to_string(counterclockwise));
    // BSP and DFF keep independent cull conventions. Reverse this triangle to
    // represent a world-facing sector, then verify both one-sided states.
    Scene positive=scene;positive.bsp_source=std::make_shared<BspWorldSource>();
    const auto positiveSentinel=std::bit_cast<float>(0x7fffffffu);
    for(auto& component:positive.vertices[0].uv0)component=positiveSentinel;
    auto positiveRenderer=CreateVulkanSceneRenderer();positiveRenderer->Build(positive);
    Check(positiveRenderer->stats().positive_uv_triangles==1 && positiveRenderer->stats().mixed_positive_uv_triangles==1,
          "Q04C positive UV sentinel triangle counts");
    Check(std::bit_cast<std::uint32_t>(positive.vertices[0].uv0[0])==0x7fffffffu,"source UV modified");
    Scene invalid=positive;invalid.vertices[0].uv0[1]=std::bit_cast<float>(0x7f800000u);
    bool invalidRejected=false;try{auto reject=CreateVulkanSceneRenderer();reject->Build(invalid);}catch(const std::exception&){invalidRejected=true;}
    Check(invalidRejected,"mixed NaN/Inf UV must remain rejected");
    renderer->Build(positive);const auto positivePixel=render(0,1.f,false);
    Check(positivePixel>=60 && positivePixel<=68,"Q04C mixed UV fallback GPU pixel");
    for(auto& vertex:positive.vertices)
        for(auto& component:vertex.uv0)component=positiveSentinel;
    positiveRenderer->Build(positive);Check(positiveRenderer->stats().positive_uv_triangles==1 &&
        positiveRenderer->stats().mixed_positive_uv_triangles==0,"Q04C all-sentinel UV triangle count");

    Scene worldScene=scene;worldScene.bsp_source=std::make_shared<BspWorldSource>();
    std::swap(worldScene.vertices[1],worldScene.vertices[2]);renderer->Build(worldScene);
    const auto cachedIdentity=render(0);
    const auto cachedRepeat=render(0);
    const auto animatedUv=render(.25f);
    const auto restoredIdentity=render(0);
    Check(cachedIdentity==cachedRepeat && cachedIdentity==restoredIdentity && animatedUv!=cachedIdentity,
          "BSP static cache must preserve animated UV and restore identity");
    const auto worldFront=render(.25f,1.f,true,SceneCulling::clockwise);
    const auto worldBack=render(.25f,1.f,true,SceneCulling::counter_clockwise);
    const auto worldNone=render(.25f,1.f,true,SceneCulling::none);
    Check(worldFront>=123 && worldFront<=132 && worldBack==0 && worldNone==worldFront,"BSP one-sided winding");
    // Two synchronous BSP draws with identical state must reuse state, while
    // retaining the same pixels and allowing the next range to start cleanly.
    auto repeatedWorld=worldScene;
    const auto originalVertices=repeatedWorld.vertices;
    repeatedWorld.vertices.insert(repeatedWorld.vertices.end(),originalVertices.begin(),originalVertices.end());
    auto duplicate=repeatedWorld.draws.front();duplicate.first=static_cast<std::uint32_t>(originalVertices.size());repeatedWorld.draws.push_back(duplicate);
    auto sectors=std::make_shared<BspWorldSource>();sectors->sectors.resize(1);sectors->sectors[0].drawCount=2;repeatedWorld.bsp_source=sectors;
    renderer->Build(repeatedWorld);raster.SetProfiling(true);
    Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);
    renderer->Render();const auto stateMetrics=raster.Metrics();
#ifdef __SWITCH__
    Check(stateMetrics.drawCalls==1,"compatible adjacent opaque BSP draws were not merged");
#else
    Check(stateMetrics.drawCalls==2 && stateMetrics.stateBindingsAvoided>=4,"synchronous BSP state bindings were not reused");
#endif
    Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
    const auto stateImage=target->CapturePixels();const auto statePixel=(32u*64u+32u)*4u;
    Check(stateImage.rgba[statePixel]>=60 && stateImage.rgba[statePixel]<=68,"BSP cached state changed pixels");
#ifdef __SWITCH__
    std::array<DrawAppearance,2> changed{};for(auto& a:changed){a.visible=true;a.color={1,1,1,1};}changed[1].uv[1][4]=.25f;
    Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);renderer->Render(changed);
    Check(raster.Metrics().drawCalls==2,"animated UV must retain distinct BSP draws");
    Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
#endif
    raster.SetProfiling(false);
    renderer->Build(scene);
    // Original sky writes at the far plane without changing depth. Draw an
    // even farther normal triangle after it, then reverse with a near triangle.
    Scene skyScene=scene;skyScene.draws[0].lightmap=-1;for(float& c:skyScene.draws[0].color)c=1.f;skyScene.textures[0].rgba={255,0,0,255};
    Scene objectScene=skyScene;objectScene.textures[0].rgba={0,255,0,255};
    for(auto& v:objectScene.vertices)v.position[2]=.99996f;
    auto skyRenderer=CreateVulkanSceneRenderer();skyRenderer->Build(skyScene);
    auto objectRenderer=CreateVulkanSceneRenderer();objectRenderer->Build(objectScene);
    SceneRenderOptions skyOptions;skyOptions.sky=true;
    const auto skyFrame=[&](bool skyFirst){Check(device->setRenderTarget(target.get(),error),error);
        Check(device->beginFrame({0,0,0,255},error),error);
        if(skyFirst){skyRenderer->Render({},skyOptions);objectRenderer->Render();}
        else{objectRenderer->Render();skyRenderer->Render({},skyOptions);}
        Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
        const auto image=target->CapturePixels();const auto c=(32u*64u+32u)*4u;
        Check(image.rgba[c]<3 && image.rgba[c+1]>250,"sky depth/write ordering differs");};
    skyFrame(true);
    for(auto& v:objectScene.vertices)v.position[2]=.5f;objectRenderer->Build(objectScene);skyFrame(false);
    // D3D9 table fog uses perspective W, or normalized Z for parallel.
    const auto fogFrame=[&](RenderFogMode mode,bool parallel){
        RenderCamera fogCamera=camera;fogCamera.projection=parallel?RenderProjection::parallel:RenderProjection::perspective;
        Check(device->setCamera(fogCamera,error),error);
        Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);
        RenderFogRuntimeState fog;fog.enabled=true;fog.mode=mode;fog.color={32,64,128,255};
        const auto bits=[](float value){return std::bit_cast<std::uint32_t>(value);};
        fog.parameters={bits(parallel?0.f:.1f),bits(parallel?2.f/9.f:.3f),bits(3.4657359f),bits(.5f)};
        if(mode==RenderFogMode::exponential_squared)fog.parameters[2]=bits(4.162773f);
        Check(device->setSceneFogState(fog,error),error);skyRenderer->Render();
        fog.enabled=false;Check(device->setSceneFogState(fog,error),error);
        Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
        const auto image=target->CapturePixels();const auto c=(32u*64u+32u)*4u;
        Check(image.rgba[c]>=141 && image.rgba[c]<=146 && image.rgba[c+1]>=30 && image.rgba[c+1]<=34 &&
            image.rgba[c+2]>=62 && image.rgba[c+2]<=66 && image.rgba[c+3]==255,"Vulkan fog factor or color differs");
    };
    fogFrame(RenderFogMode::linear,false);fogFrame(RenderFogMode::linear,true);
    fogFrame(RenderFogMode::constant,false);fogFrame(RenderFogMode::exponential,false);fogFrame(RenderFogMode::exponential_squared,false);
    // M05/1 original fog record: ARGB FFC9FFE7, linear start 1461/end 11066.
    Scene m05FogScene=skyScene;for(auto& v:m05FogScene.vertices){v.position[0]*=10000.f;v.position[1]*=10000.f;v.position[2]=6263.5f;}
    auto m05FogRenderer=CreateVulkanSceneRenderer();m05FogRenderer->Build(m05FogScene);
    RenderCamera m05Camera;m05Camera.nearPlane=1.f;m05Camera.farPlane=20000.f;m05Camera.viewWindow={1,1};
    Check(device->setCamera(m05Camera,error),error);Check(device->setRenderTarget(target.get(),error),error);
    Check(device->beginFrame({0,0,0,255},error),error);RenderFogRuntimeState m05Fog;
    m05Fog.enabled=true;m05Fog.mode=RenderFogMode::linear;m05Fog.color={201,255,231,255};
    m05Fog.parameters={std::bit_cast<std::uint32_t>(1461.f),std::bit_cast<std::uint32_t>(11066.f),std::bit_cast<std::uint32_t>(.001f),0};
    Check(device->setSceneFogState(m05Fog,error),error);m05FogRenderer->Render();m05Fog.enabled=false;Check(device->setSceneFogState(m05Fog,error),error);
    Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
    const auto m05Image=target->CapturePixels();const auto m05Center=(32u*64u+32u)*4u;
    Check(m05Image.rgba[m05Center]>=226 && m05Image.rgba[m05Center]<=230 &&
          m05Image.rgba[m05Center+1]>=125 && m05Image.rgba[m05Center+1]<=130 &&
          m05Image.rgba[m05Center+2]>=113 && m05Image.rgba[m05Center+2]<=118,"M05/1 original fog pixel differs");
    Check(device->setCamera(camera,error),error);
    // Parameters recovered from the real CombatWorld/M01 ltMap material.
    scene.saturation={.87f,.95f,1.f};scene.brightness=.04f;
    scene.textures[0].rgba={96,144,192,255};renderer->Build(scene);
    DrawAppearance m01;m01.visible=true;m01.color={150.f/255.f,150.f/255.f,150.f/255.f,1.f};
    Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);
    renderer->Render(std::span<const DrawAppearance>(&m01,1));Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
    const auto reference=target->CapturePixels();const auto center=(32u*64u+32u)*4u;
    Check(reference.rgba[center]>=24 && reference.rgba[center]<=28 && reference.rgba[center+1]>=40 && reference.rgba[center+1]<=44 &&
          reference.rgba[center+2]>=57 && reference.rgba[center+2]<=61 && reference.rgba[center+3]==255,
          "M01 ltMap brightness/saturation/material color differs");
    m01.uv[1][4]=.75f;
    Check(device->setRenderTarget(target.get(),error),error);Check(device->beginFrame({0,0,0,255},error),error);
    renderer->Render(std::span<const DrawAppearance>(&m01,1));Check(device->endFrame(error),error);Check(device->present(error),error);Check(device->setRenderTarget(nullptr,error),error);
    const auto alphaReference=target->CapturePixels();
    Check(alphaReference.rgba[center]>=49 && alphaReference.rgba[center]<=53 &&
          alphaReference.rgba[center+1]>=82 && alphaReference.rgba[center+1]<=86 &&
          alphaReference.rgba[center+2]>=115 && alphaReference.rgba[center+2]<=120 &&
          alphaReference.rgba[center+3]>=131 && alphaReference.rgba[center+3]<=135,
          "M01 ltMap brightness/lightmap alpha differs");
    std::cout<<"Vulkan scene lightmap GPU UV, saturation, alpha test, blending and culling passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
