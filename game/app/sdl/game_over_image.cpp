#include "game_over_image.h"
#include "core/effects/effect_transform.h"
#include "core/resources/game_path.h"
#include "core/effects/render_backend.h"
#include "core/effects/image_texture.h"
#include "core/resources/package.h"
#include <fstream>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct ChapterGameOverImage::Impl {
    std::filesystem::path game_data;
    portable::RenderBackend& backend;
    std::unique_ptr<portable::EffectRenderer> renderer;
    std::unique_ptr<std::ifstream> stream;
    std::unique_ptr<portable::PackageReader> package;
    portable::Scene scene;
    bool loaded{};
    explicit Impl(std::filesystem::path path,portable::RenderBackend& value):game_data(std::move(path)),backend(value){}
    void OpenPackage(){
        if(package || stream)throw std::logic_error("GameOver UI package already open");
        auto next_stream=std::make_unique<std::ifstream>(portable::ResolveOriginalPath(game_data/"ui.cpk"),std::ios::binary);
        if(!*next_stream)throw std::runtime_error("GameOver UI package unavailable");
        auto next_package=std::make_unique<portable::PackageReader>(*next_stream);
        stream=std::move(next_stream);package=std::move(next_package);
    }
    void ClosePackage(){if(!package || !stream)throw std::logic_error("GameOver UI package not open");package.reset();stream.reset();}
    void Load(){
        if(loaded || !package || !backend.device().resourceChangesAllowed())throw std::logic_error("GameOver image load requires an open package and idle device");
        if(!package->Find("CombatOver.PNG"))throw std::runtime_error("original CombatOver.PNG unavailable");
        auto image=portable::DecodeOriginalTexture(package->Read("CombatOver.PNG"),false);
        portable::Scene next;next.saturation={1.f,1.f,1.f};next.textures.push_back(std::move(image));
        constexpr float positions[6][2]={{-1,1},{1,1},{1,-1},{-1,1},{1,-1},{-1,-1}};
        // The RenderWare-compatible projection maps world +X to screen left.
        // This full-screen image must sample its left edge at that side.
        constexpr float uv[6][2]={{1,0},{0,0},{0,1},{1,0},{0,1},{1,1}};
        for(unsigned i=0;i<6;++i){portable::Vertex vertex{};vertex.position[0]=positions[i][0];vertex.position[1]=positions[i][1];vertex.position[2]=1.f;
            vertex.uv0[0]=uv[i][0];vertex.uv0[1]=uv[i][1];for(float& color:vertex.color)color=1.f;next.vertices.push_back(vertex);}
        portable::Draw draw{};draw.count=6;draw.diffuse=0;draw.lightmap=-1;for(float& color:draw.color)color=1.f;
        next.draws.push_back(draw);
        auto next_renderer=backend.createEffect();if(!next_renderer)throw std::runtime_error("GameOver effect renderer unavailable");
        next_renderer->Build(next.textures);renderer=std::move(next_renderer);scene=std::move(next);loaded=true;
    }
    void Release(){if(!loaded)return;if(!backend.device().resourceChangesAllowed())throw std::logic_error("GameOver image release requires an idle device");renderer.reset();scene={};loaded=false;}
    void PrepareFrame(){
        if(!loaded)throw std::logic_error("GameOver image is not loaded");
        portable::RenderCamera camera;camera.projection=portable::RenderProjection::parallel;camera.nearPlane=.1f;camera.farPlane=10.f;camera.viewWindow={1.f,1.f};
        std::string error;if(!backend.device().setCamera(camera,error))throw std::runtime_error("GameOver camera: "+error);
    }
    void Draw(std::uint32_t frame,std::uint32_t width,std::uint32_t height,std::uint8_t alpha){
        if(!loaded || !frame || !width || !height)throw std::logic_error("GameOver image draw unavailable");
        for(auto& vertex:scene.vertices)vertex.color[3]=static_cast<float>(alpha)/255.f;
        portable::EffectRenderState state;state.depth_test=false;
        (void)renderer->Render(scene.vertices,scene.draws,portable::IdentityEffectMatrix(),state);
    }
};
ChapterGameOverImage::ChapterGameOverImage(std::filesystem::path path,portable::RenderBackend& backend):impl_(std::make_unique<Impl>(std::move(path),backend)){}
ChapterGameOverImage::~ChapterGameOverImage(){impl_->Release();}
void ChapterGameOverImage::OpenPackage(){impl_->OpenPackage();}
void ChapterGameOverImage::Load(){impl_->Load();}
void ChapterGameOverImage::ClosePackage(){impl_->ClosePackage();}
void ChapterGameOverImage::Release(){impl_->Release();}
void ChapterGameOverImage::PrepareFrame(){impl_->PrepareFrame();}
void ChapterGameOverImage::Draw(std::uint32_t frame,std::uint32_t width,std::uint32_t height,std::uint8_t alpha){impl_->Draw(frame,width,height,alpha);}
}
