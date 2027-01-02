#include "gpu_test_readback.h"
#include "../../render/vulkan/librw_vulkan_device.h"
#include "../../render/vulkan/rmlui_vulkan_host.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../ui/rmlui/host/context_geometry.h"

#include <RmlUi/Core.h>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace pal4::vulkan;

namespace {
void Check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void Verify(const GpuTestReadback& readback, const Host& host) {
    const auto pixels = readback.ReadRgb();
    const auto format = host.format();
    const auto rgb = [&](unsigned x, unsigned y) {
        const auto* p = pixels.data() + (std::size_t(y) * host.extent().width + x) * 3;
        return std::array<int, 3>{p[0], p[1], p[2]};
    };
    const auto blended = rgb(15, 15);
    const auto inside = rgb(55, 15);
    const auto clipped = rgb(65, 15);
    const auto transformed = rgb(105, 25);
    const auto original = rgb(95, 25);
    const bool srgb = format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB;
    const int half = srgb ? 188 : 128;
    Check(blended[0] < 4 && std::abs(blended[1] - half) < 7 && std::abs(blended[2] - half) < 7,
          "RmlUi premultiplied blend mismatch");
    Check(inside == std::array<int, 3>{255, 0, 0}, "RmlUi scissor interior did not draw");
    Check(clipped == std::array<int, 3>{0, 0, 255}, "RmlUi overflow escaped scissor");
    Check(transformed == std::array<int, 3>{255, 255, 255} &&
          original == std::array<int, 3>{0, 0, 255}, "RmlUi transform mismatch");
}

struct LibrwEngine {
    ~LibrwEngine() {
        if (rw::Engine::state == rw::Engine::Started) rw::Engine::stop();
        if (rw::Engine::state == rw::Engine::Opened) rw::Engine::close();
        if (rw::Engine::state == rw::Engine::Initialized) rw::Engine::term();
    }

    static void RejectAtomic(void*, rw::Atomic*, rw::vulkan::AtomicPipeline) {
        throw std::logic_error("RmlUi draw test unexpectedly submitted a scene atomic");
    }
};
}

int main(int argc, char** argv) try {
    Check(argc == 5, "usage: pal4-vulkan-rmlui-draw-test VERT_SPV FRAG_SPV UI_ASSETS LOG");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO) == 0, SDL_GetError());
    struct SdlScope { ~SdlScope() { SDL_Quit(); } } sdl;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("RmlUi Vulkan readback", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                         320, 240, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    Check(bool(window), SDL_GetError());
    auto host = CreateSdlHost(window.get());
    auto device = CreateRenderDevice(*host);
    LibrwEngine engine;
    Check(rw::Engine::init(), "librw init");
    auto params = MakeLibrwVulkanOpenParams({&engine, LibrwEngine::RejectAtomic});
    Check(rw::Engine::open(&params) && rw::Engine::start(), "librw Vulkan startup");
    RmlVulkanHost ui(*host, *device, argv[1], argv[2], argv[3], argv[4]);
    auto* document = ui.Context().LoadDocumentFromMemory(R"rml(
        <rml><head><style>body { margin:0; } div { position:absolute; }</style></head><body>
        <div style='left:10px;top:10px;width:20px;height:20px;background-color:#00ff0080;'/>
        <div style='left:50px;top:10px;width:10px;height:10px;overflow:hidden;clip:always;'>
            <div style='left:0;top:0;width:40px;height:40px;background-color:red;'/>
        </div>
        <div style='left:90px;top:20px;width:20px;height:20px;transform:translate(10px,0px);background-color:white;'/>
        </body></rml>
    )rml");
    Check(document != nullptr, "create RmlUi readback document");
    document->Show();
    GpuTestReadback readback(*host);
    readback.Allocate();
    std::string error;
    if (!device->beginFrame({0, 0, 255, 255}, error)) throw std::runtime_error(error);
    ui.Draw([&] { ui.Context().Update(); ui.Context().Render(); });
    if (!device->endFrame(error)) throw std::runtime_error(error);
    readback.Record();
    if (!device->present(error)) throw std::runtime_error(error);
    host->WaitIdle();
    Verify(readback, *host);
    // The original 101G portrait crop is 199x237, including alpha. Exercise
    // the actual Rml texture upload and sampling path with that NPOT shape.
    auto* render=Rml::GetRenderInterface();Check(render!=nullptr,"Rml render interface missing");
    std::vector<Rml::byte> portrait(199u*237u*4u);
    for(std::size_t i=0;i<portrait.size();i+=4){portrait[i]=128;portrait[i+1]=0;portrait[i+2]=0;portrait[i+3]=128;}
    const auto portraitTexture=render->GenerateTexture({portrait.data(),portrait.size()},{199,237});Check(portraitTexture!=0,"NPOT portrait texture creation failed");
    const Rml::ColourbPremultiplied white{255,255,255,255};
    const Rml::Vertex quad[]={{{10,10},white,{0,0}},{{50,10},white,{1,0}},{{50,50},white,{1,1}},{{10,50},white,{0,1}}};
    const int indices[]={0,1,2,0,2,3};
    const auto geometry=render->CompileGeometry({quad,4},{indices,6});
    Check(geometry!=0,"NPOT portrait geometry failed");
    // The first 65536 vertices form no triangles. A narrowed index buffer
    // would silently miss the green quad at the end of this geometry.
    Rml::CompiledGeometryHandle wide{};
    {
        constexpr int base=65536;
        std::vector<Rml::Vertex> vertices(base,quad[0]);
        for(auto vertex:quad){
            vertex.colour=Rml::ColourbPremultiplied{0,255,0,255};
            vertices.push_back(vertex);
        }
        const int high[]={base,base+1,base+2,base,base+2,base+3};
        wide=render->CompileGeometry({vertices.data(),vertices.size()},{high,6});
        Check(wide!=0,"wide Rml index geometry failed");
    }
    for(int frame=0;frame<2;++frame){
        Check(device->beginFrame({0,0,255,255},error),error);
        ui.Draw([&]{
            render->EnableScissorRegion(false);render->SetTransform(nullptr);
            render->RenderGeometry(geometry,{0,0},portraitTexture);
            if(frame==0){
                render->RenderGeometry(wide,{60,0},0);
                render->ReleaseGeometry(wide);
            }
            const auto extent=host->extent();
            ui.SetLogicalSize(int(extent.width)*2,int(extent.height)*2);
            render->RenderGeometry(geometry,{220,20},0);
            ui.SetLogicalSize(int(extent.width),int(extent.height));
            render->RenderGeometry(geometry,{150,0},portraitTexture);
        });
        Check(device->endFrame(error),error);readback.Record();Check(device->present(error),error);host->WaitIdle();
        const auto pixels=readback.ReadRgb();const auto pixel=(std::size_t(30)*host->extent().width+30)*3;
        const bool srgb=host->format()==VK_FORMAT_B8G8R8A8_SRGB||host->format()==VK_FORMAT_R8G8B8A8_SRGB;
        const int half=srgb?188:128;Check(std::abs(int(pixels[pixel])-half)<7 && pixels[pixel+1]<4 && std::abs(int(pixels[pixel+2])-half)<7,"NPOT premultiplied alpha portrait mismatch");
        const auto sample=[&](int x,int y){
            const auto offset=(std::size_t(y)*host->extent().width+x)*3;
            return std::array<int,3>{pixels[offset],pixels[offset+1],pixels[offset+2]};
        };
        const std::array<int,3> blue{0,0,255},green{0,255,0};
        Check(sample(90,30)==(frame==0?green:blue),"wide or released UI geometry corrupted the frame");
        Check(sample(125,25)==std::array<int,3>{255,255,255} && sample(250,50)==blue,
              "same-frame UI logical size or texture reset was ignored");
        Check(sample(180,30)==sample(30,30),"UI scratch leaked indices, texture or logical dimensions");
    }
#ifdef __SWITCH__
    // New map-like textures can be generated and their CPU owners released
    // while the two scene slots are still in flight. The sampled GPU image and
    // upload staging must remain alive until the respective fences retire.
    for(int frame=0;frame<3;++frame){
        std::vector<Rml::byte> pixels(17u*13u*4u);
        for(std::size_t i=0;i<pixels.size();i+=4){pixels[i]=frame==2?0:255;pixels[i+1]=frame==2?255:0;pixels[i+2]=0;pixels[i+3]=255;}
        const auto texture=render->GenerateTexture({pixels.data(),pixels.size()},{17,13});
        Check(texture!=0,"dynamic UI texture creation failed");
        Check(device->beginFrame({0,0,0,255},error),error);
        ui.Draw([&]{render->EnableScissorRegion(false);render->SetTransform(nullptr);render->RenderGeometry(geometry,{0,0},texture);});
        render->ReleaseTexture(texture);
        Check(device->endFrame(error),error);if(frame==2)readback.Record();Check(device->present(error),error);
    }
    host->WaitIdle();
    {const auto pixels=readback.ReadRgb();const auto pixel=(std::size_t(30)*host->extent().width+30)*3;
     Check(pixels[pixel]<4 && pixels[pixel+1]>245 && pixels[pixel+2]<4,"dynamic UI queued texture lifetime/color mismatch");}
#endif
    auto* runs=dynamic_cast<pal4::rmlui::ContextGeometry*>(render);
    Check(runs!=nullptr,"missing Vulkan UI geometry scope");
    const auto paint=[&](bool grouped){
        Check(device->beginFrame({0,0,255,255},error),error);
        ui.Draw([&]{
            render->EnableScissorRegion(false);
            if(grouped){
                bool caught=false;
                try{runs->DrawGeometryRun([&]{
                    render->RenderGeometry(geometry,{240,120},portraitTexture);
                    throw std::runtime_error("abandon pending batch");
                });}catch(const std::runtime_error&){caught=true;}
                Check(caught,"UI run exception swallowed");
            }
            const auto temporary=render->GenerateTexture({portrait.data(),portrait.size()},{199,237});
            const auto sequence=[&]{
                for(int i=0;i<1060;++i)
                    render->RenderGeometry(geometry,{float(i%50)*3.25f,float(i/50)*3.75f},portraitTexture);
                render->EnableScissorRegion(true);
                render->SetScissorRegion(Rml::Rectanglei::FromPositionSize({150,10},{35,70}));
                render->RenderGeometry(geometry,{140,20},portraitTexture);
                render->SetScissorRegion(Rml::Rectanglei::FromPositionSize({175,35},{30,80}));
                render->RenderGeometry(geometry,{155,20},portraitTexture);
                render->EnableScissorRegion(false);
                render->RenderGeometry(geometry,{190,110},0);
                render->RenderGeometry(geometry,{190,110},temporary);
                render->ReleaseTexture(temporary);
                render->RenderGeometry(geometry,{215,110},portraitTexture);
            };
            if(grouped)runs->DrawGeometryRun(sequence);else sequence();
        });
        Check(device->endFrame(error),error);readback.Record();Check(device->present(error),error);host->WaitIdle();
        return readback.ReadRgb();
    };
    const auto immediate=paint(false),grouped=paint(true);
    Check(!immediate.empty() && immediate==grouped,"ordered UI run changed rendered pixels");
    render->ReleaseGeometry(geometry);render->ReleaseTexture(portraitTexture);
    std::cout << "RmlUi Vulkan pixel readback passed for blend, scissor, transform and NPOT alpha texture\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
