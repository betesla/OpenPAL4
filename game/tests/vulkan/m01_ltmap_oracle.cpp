#include "../../render/vulkan/atomic_raster.h"
#include "../../render/vulkan/atomic_submission.h"
#include "../../render/vulkan/librw_vulkan_device.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include <rw.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
using namespace pal4::vulkan;
using namespace pal4::portable;
namespace {
void Check(bool v,const char* text){if(!v)throw std::runtime_error(text);}
struct Vertex {float position[3],uv0[2],uv1[2],color[4];};
static_assert(sizeof(Vertex)==44);
std::vector<std::uint8_t> Read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary|std::ios::ate);Check(bool(f),"M01 oracle input missing");const auto n=f.tellg();Check(n>0 && n<128*1024*1024,"M01 oracle input size");std::vector<std::uint8_t> b(static_cast<std::size_t>(n));f.seekg(0);f.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(n));Check(bool(f),"M01 oracle input read");return b;}
struct Texture {rw::Texture* value{};explicit Texture(const std::filesystem::path& path){
    const auto b=Read(path);Check(b.size()>=8,"M01 texture header");std::uint32_t w{},h{};std::memcpy(&w,b.data(),4);std::memcpy(&h,b.data()+4,4);
    Check(w && h && b.size()==8u+std::size_t(w)*h*4,"M01 texture dimensions");auto* r=rw::Raster::create(w,h,32,rw::Raster::TEXTURE|rw::Raster::C8888);Check(r && r->pixels,"M01 texture raster");
    std::memcpy(r->pixels,b.data()+8,b.size()-8);value=rw::Texture::create(r);if(!value){r->destroy();throw std::runtime_error("M01 texture create");}
    value->setFilter(rw::Texture::LINEAR);value->setAddressU(rw::Texture::WRAP);value->setAddressV(rw::Texture::WRAP);
}~Texture(){if(value)value->destroy();}};
}
int main(int argc,char** argv)try{
    Check(argc==5,"usage: m01-ltmap-oracle INPUT NEW_OUTPUT VERT_SPV FRAG_SPV");
    const std::filesystem::path input=argv[1],output=argv[2];Check(std::filesystem::create_directory(output),"M01 oracle output must be new");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}}quit;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(SDL_CreateWindow("M01 ltMap oracle",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());auto host=CreateSdlHost(window.get());auto device=CreateRenderDevice(*host);
    AtomicRaster raster(*host,*device,argv[3],argv[4]);AtomicSubmission submission(raster,*device);
    struct Engine{~Engine(){if(rw::Engine::state==rw::Engine::Started)rw::Engine::stop();if(rw::Engine::state==rw::Engine::Opened)rw::Engine::close();if(rw::Engine::state==rw::Engine::Initialized)rw::Engine::term();}}engine;
    Check(rw::Engine::init(),"librw init");rw::registerMeshPlugin();rw::registerSkinPlugin();rw::registerMatFXPlugin();auto params=MakeLibrwVulkanOpenParams(submission.Callback());
    Check(rw::Engine::open(&params),"librw open");Check(rw::Engine::start(),"librw start");
    {
        Texture diffuse(input/"diffuse.bin"),light(input/"lightmap.bin");std::string error;
        auto target=CreateVulkanRenderTexture(*host,*device,{800,600,RenderTextureFormat::rgba8},error);Check(bool(target),error.c_str());
        for(int draw:{44,61}){
            const auto bytes=Read(input/("draw-"+std::to_string(draw)+".bin"));Check(bytes.size()%sizeof(Vertex)==0,"M01 vertices size");
            std::vector<Vertex> source(bytes.size()/sizeof(Vertex));std::memcpy(source.data(),bytes.data(),bytes.size());Check(!source.empty() && source.size()%3==0,"M01 vertices count");
            const auto settingsBytes=Read(input/("draw-"+std::to_string(draw)+"-settings.bin"));Check(settingsBytes.size()==8*sizeof(float),"M01 settings size");std::array<float,8> settings{};std::memcpy(settings.data(),settingsBytes.data(),settingsBytes.size());
            float minx=std::numeric_limits<float>::infinity(),maxx=-minx,minz=minx,maxz=-minx;
            for(const auto& v:source){minx=std::min(minx,v.position[0]);maxx=std::max(maxx,v.position[0]);minz=std::min(minz,v.position[2]);maxz=std::max(maxz,v.position[2]);}Check(maxx>minx && maxz>minz,"M01 bounds");
            AtomicMesh mesh;mesh.vertices.reserve(source.size());mesh.indices.reserve(source.size());
            for(std::size_t i=0;i<source.size();i+=3){const auto invalid=[&](std::size_t j){return !std::isfinite(source[j].uv0[0])||!std::isfinite(source[j].uv0[1]);};const bool zero=invalid(i)||invalid(i+1)||invalid(i+2);
                for(unsigned j=0;j<3;++j){const auto& v=source[i+j];const float x=20.f+(v.position[0]-minx)*760.f/(maxx-minx);const float y=20.f+(v.position[2]-minz)*560.f/(maxz-minz);
                    AtomicVertex vertex{{2.f*(x+.5f)/800.f-1.f,2.f*(y+.5f)/600.f-1.f,0.f},{zero?0.f:v.uv0[0],zero?0.f:v.uv0[1]},
                        {v.color[0],v.color[1],v.color[2],v.color[3]},{v.uv1[0],v.uv1[1]}};
                    mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()));mesh.vertices.push_back(vertex);}}
            AtomicBatch batch{};batch.indexCount=static_cast<std::uint32_t>(mesh.indices.size());batch.texture=diffuse.value;batch.lightTexture=light.value;batch.blend=0;batch.alphaCutoff=0.f;
            const float bright=1.f+settings[3];batch.color={settings[4]*settings[0]*bright,settings[5]*settings[1]*bright,settings[6]*settings[2]*bright,settings[7]*bright};mesh.batches.push_back(batch);
            Check(device->setRenderTarget(target.get(),error),error.c_str());Check(device->beginFrame({18,52,86,255},error),error.c_str());raster.Begin();
            const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};raster.Draw(mesh,identity);
            Check(device->endFrame(error),error.c_str());Check(device->present(error),error.c_str());Check(device->setRenderTarget(nullptr,error),error.c_str());
            const auto pixels=target->CapturePixels();std::ofstream f(output/("draw-"+std::to_string(draw)+".rgba"),std::ios::binary);
            f.write(reinterpret_cast<const char*>(pixels.rgba.data()),static_cast<std::streamsize>(pixels.rgba.size()));Check(bool(f),"M01 oracle output write");
        }
    }
    std::cout<<"M01 original-input Vulkan ltMap captures complete (zero-triangle UV)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
