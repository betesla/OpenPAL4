#include "../../render/vulkan/atomic_raster.h"
#include "core/scene/rw_box_compat.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
void Check(bool value,const std::string& message) {
    if(!value)throw std::runtime_error(message);
}

BspWorldSource ReceiverWorld() {
    BspWorldSource world;
    world.root={true,0};
    auto& sector=world.sectors.emplace_back();
    sector.vertices={{{-.85f,-.7f,3}},{{-.55f,-.08f,3}},{{-.25f,-.7f,3}},
                     {{.25f,-.7f,3}},{{.55f,-.08f,3}},{{.85f,-.7f,3}}};
    sector.triangles={{{0,1,2},0},{{3,4,5},0}};
    rw_collision::Tree tree;
    tree.minimum={-.85f,-.7f,3};
    tree.maximum={.85f,-.08f,3};
    tree.entry_count=2;
    rw_collision::ValidateTree(tree);
    sector.collision=std::move(tree);
    return world;
}

AtomicMesh Triangle(float z,const std::array<float,4>& color) {
    AtomicMesh mesh;
    mesh.vertices={{{.85f,-.3f,z},{0,0},{1,1,1,1}},
                   {{.55f,.32f,z},{0,0},{1,1,1,1}},
                   {{.25f,-.3f,z},{0,0},{1,1,1,1}}};
    mesh.indices={0,1,2};
    mesh.batches={{0,3,color,nullptr}};
    return mesh;
}
}

int main(int argc,char** argv) try {
    Check(argc==3,"usage: pal4-vulkan-shadow-projection-test VERT_SPV FRAG_SPV");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct SdlScope {~SdlScope(){SDL_Quit();}} sdl;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("PAL4 Vulkan shadow projection",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,
                         160,120,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());
    auto host=CreateSdlHost(window.get());
    auto backend=CreateVulkanBackend(*host,argv[1],argv[2]);
    auto& device=backend->device();
    AtomicRaster geometry(*host,device,argv[1],argv[2]);
    std::string error;
    auto mask=backend->createRenderTexture({8,8,RenderTextureFormat::rgb8},error);
    Check(bool(mask),error);
    auto target=backend->createRenderTexture({120,80,RenderTextureFormat::rgba8},error);
    Check(bool(target),error);
    RenderTexturePixels pixels;
    pixels.options=mask->options();
    pixels.rgba.resize(8*8*4,255);
    for(std::size_t i=0;i<64;++i)
        if(i%8>=4)for(std::size_t c=0;c<3;++c)pixels.rgba[i*4+c]=0;
    mask->RestorePixels(pixels);
    RenderCamera camera;
    camera.projection=RenderProjection::parallel;
    camera.viewWindow={1,1};
    camera.farPlane=10;
    Check(device.setCamera(camera,error),error);

    const auto world=ReceiverWorld();
    const ShadowProjectionQuery query=[&](const auto& box,const auto& visit){
        rw_collision::ForAllWorldBoxIntersections(world,box.minimum,box.maximum,
            [&](const rw_collision::WorldBoxHit& hit){
                visit({hit.normal,{*hit.vertices[0],*hit.vertices[1],*hit.vertices[2]}});
                return true;
            });
    };
    ShadowProjectionInput input;
    input.camera_world={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    input.matrix_flags=3;
    input.view_window=1;
    input.box={{-1,-1,2},{1,1,4}};

    const auto render=[&](float intensity,bool occlusion,bool afterShadow){
        Check(device.setRenderTarget(target.get(),error),error);
        Check(device.beginFrame({200,200,200,255},error),error);
        if(occlusion || afterShadow)geometry.Begin();
        if(occlusion)geometry.Draw(Triangle(2,{0,1,0,1}),CurrentViewProjection(device));
        input.intensity=intensity;
        ShadowProjectionStats stats;
        Check(device.renderShadowProjection(*mask,input,query,stats,error),error);
        Check(stats.triangles==2 && stats.batches==1 && stats.vertices==6,"unexpected BSP BOX projection statistics");
        if(afterShadow)geometry.Draw(Triangle(4,{0,0,1,1}),CurrentViewProjection(device));
        Check(device.endFrame(error),error);
        Check(device.present(error),error);
        Check(device.setRenderTarget(nullptr,error),error);
        return target->CapturePixels().rgba;
    };
    const auto at=[](const auto& data,unsigned x){
        const auto offset=(40u*120+x)*4;
        return std::array<int,3>{data[offset],data[offset+1],data[offset+2]};
    };
    const auto grey=[](const std::array<int,3>& value,int expected){
        return std::abs(value[0]-expected)<=2 && value[0]==value[1] && value[1]==value[2];
    };
    const auto positive=render(.5f,false,false);
    Check(grey(at(positive,27),100) && grey(at(positive,93),200),"inverse mask blend or mask orientation is wrong");
    const auto negative=render(-.5f,false,false);
    Check(grey(at(negative,27),100) && grey(at(negative,93),0),"source-color mask blend is wrong");
    const auto depth=render(.5f,true,false);
    Check(at(depth,27)==std::array<int,3>{0,255,0},"shadow ignored nearer depth");
    const auto noDepthWrite=render(.5f,false,true);
    Check(at(noDepthWrite,27)==std::array<int,3>{0,0,255},"shadow unexpectedly wrote receiver depth");
    std::cout<<"Vulkan shadow BOX projection readback passed for both blend branches, UV orientation and depth\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
