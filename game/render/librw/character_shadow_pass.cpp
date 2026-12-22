#include "core/characters/character_shadow_pass.h"
#include "render/librw/scene_material_lighting.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
using Vec3 = std::array<float, 3>;
Vec3 Add(Vec3 a, Vec3 b) { return {a[0]+b[0],a[1]+b[1],a[2]+b[2]}; }
Vec3 Mul(Vec3 a, float s) { return {a[0]*s,a[1]*s,a[2]*s}; }
float Dot(Vec3 a, Vec3 b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
Vec3 Cross(Vec3 a, Vec3 b) { return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}; }
Vec3 Normalize(Vec3 v, const char* message) {
    const float length = std::sqrt(Dot(v,v));
    if (!std::isfinite(length) || length < 1e-5f) throw std::invalid_argument(message);
    return Mul(v,1.0f/length);
}
Vec3 TransformPoint(const Matrix& m, Vec3 p) {
    return {m[0]*p[0]+m[4]*p[1]+m[8]*p[2]+m[12],
            m[1]*p[0]+m[5]*p[1]+m[9]*p[2]+m[13],
            m[2]*p[0]+m[6]*p[1]+m[10]*p[2]+m[14]};
}
float MaxScale(const Matrix& m) {
    const auto length=[&](unsigned i){return std::sqrt(m[i]*m[i]+m[i+1]*m[i+1]+m[i+2]*m[i+2]);};
    return std::max({length(0),length(4),length(8)});
}
}

struct ChapterCharacterShadowPass::Impl {
    RenderBackend& backend;
    std::unique_ptr<ActorRenderer> maskActor;
    std::unique_ptr<RenderTexture> mask;
    std::array<float,4> localSphere{};
    ShadowProjectionInput projection;
    bool ready{};

    Impl(RenderBackend& owner, const Actor& source, bool darkCaster) : backend(owner) {
        Actor actor=source;
        const auto bounds=ActorBindSphere(actor);
        if (!bounds) throw std::invalid_argument("character shadow requires original actor bounds");
        localSphere=*bounds;
        actor.dff_source.reset();
        actor.mesh.dff_source.reset();
        for(auto& texture:actor.mesh.textures){
            if(texture.rgba.size()!=static_cast<std::size_t>(texture.width)*texture.height*4)
                throw std::invalid_argument("character shadow source texture has invalid RGBA storage");
            auto& rgba=texture.rgba.Edit();
            for(std::size_t pixel=0;pixel<rgba.size();pixel+=4)
                rgba[pixel]=rgba[pixel+1]=rgba[pixel+2]=darkCaster?0:255;
            texture.blocks.reset();
        }
        for(auto& vertex:actor.mesh.vertices)vertex.color[0]=vertex.color[1]=vertex.color[2]=1.0f;
        for(auto& draw:actor.mesh.draws)draw.color[0]=draw.color[1]=draw.color[2]=1.0f;
        if(actor.render_bindings){
            for(auto& material:actor.render_bindings->materials)material[0]=material[1]=material[2]=255;
            // RenderWare Geometry::LIGHT is 0x20; PRELIT (0x08) carries
            // opacity and stays intact with the neutralized white vertex RGB.
            for(auto& flags:actor.render_bindings->geometry_flags)flags&=~0x20u;
        }
        maskActor=backend.createActor();
        if (!maskActor) throw std::runtime_error("character shadow actor allocation failed");
        maskActor->Build(actor);
        std::string error;
        mask=backend.createRenderTexture({256,256,RenderTextureFormat::rgb8},error);
        if (!mask) throw std::runtime_error(error.empty()?"character shadow mask allocation failed":error);
    }

    void Update(std::span<const Matrix> frames,const Matrix& model,Vec3 sun,float strength) {
        ready=false;
        if (!backend.device().resourceChangesAllowed())
            throw std::logic_error("character shadow mask update requires an idle device");
        if (!std::isfinite(strength)||strength<0||strength>1)
            throw std::invalid_argument("character shadow strength is outside [0,1]");
        for (float v:model) if (!std::isfinite(v)) throw std::invalid_argument("character shadow model is nonfinite");
        for (float v:sun) if (!std::isfinite(v)) throw std::invalid_argument("character shadow direction is nonfinite");
        sun=Normalize(sun,"character shadow direction is empty");
        const auto center=TransformPoint(model,{localSphere[0],localSphere[1],localSphere[2]});
        const float radius=localSphere[3]*MaxScale(model);
        if (!std::isfinite(radius)||radius<=0) throw std::invalid_argument("character shadow bound radius is invalid");
        maskActor->SetFrames(frames);
        maskActor->SetInstanceMatrix(model);

        const auto travel=Mul(sun,-1.0f);
        const Vec3 reference=std::abs(Dot(travel,{0,1,0}))>.94f?Vec3{1,0,0}:Vec3{0,1,0};
        const auto right=Normalize(Cross(reference,travel),"character shadow camera right axis is empty");
        const auto up=Normalize(Cross(travel,right),"character shadow camera up axis is empty");
        const float cameraDistance=radius*5.0f+1.0f;
        RenderCamera camera;camera.projection=RenderProjection::parallel;
        camera.at=travel;camera.right=right;camera.up=up;camera.eye=Add(center,Mul(sun,cameraDistance));
        camera.nearPlane=.1f;camera.farPlane=cameraDistance+radius*4.0f;
        const float view=radius*2.5f;camera.viewWindow={view,view};
        projection.camera_world={right[0],right[1],right[2],0,up[0],up[1],up[2],0,
            travel[0],travel[1],travel[2],0,camera.eye[0],camera.eye[1],camera.eye[2],1};
        projection.matrix_flags=3;projection.view_window=view;projection.intensity=strength;projection.mode=0;
        const float extent=radius*8.0f;
        projection.box.minimum={center[0]-extent,center[1]-extent,center[2]-extent};
        projection.box.maximum={center[0]+extent,center[1]+extent,center[2]+extent};
        std::string error;
        {
            graphics::ScopedSceneMaterialLighting unlitMask(false);
            if (!backend.device().renderShadowMask(*mask,*maskActor,camera,error))
                throw std::runtime_error(error);
        }
        auto pixels=mask->CapturePixels();
        if(pixels.rgba.size()!=256u*256u*4u)throw std::runtime_error("character shadow capture has an invalid size");
        std::array<unsigned,3> background{};
        constexpr std::array<std::size_t,4> corners{0,255,255u*256u,256u*256u-1};
        for(auto pixel:corners)for(unsigned c=0;c<3;++c)background[c]+=pixels.rgba[pixel*4+c];
        for(auto& channel:background)channel=(channel+2)/4;
        for(std::size_t pixel=0;pixel<256u*256u;++pixel){
            unsigned pixelDifference{};
            for(unsigned c=0;c<3;++c)pixelDifference+=static_cast<unsigned>(std::abs(int(pixels.rgba[pixel*4+c])-int(background[c])));
            // Positive projection strength uses INVSRCCOLOR: white silhouette
            // darkens the receiver; black outside preserves its current color.
            const std::uint8_t value=pixelDifference>18?255:0;
            pixels.rgba[pixel*4]=pixels.rgba[pixel*4+1]=pixels.rgba[pixel*4+2]=value;
            pixels.rgba[pixel*4+3]=255;
        }
        mask->RestorePixels(pixels);
        ready=true;
    }
};

ChapterCharacterShadowPass::ChapterCharacterShadowPass(RenderBackend& backend,const Actor& actor,bool darkCaster)
    :impl_(std::make_unique<Impl>(backend,actor,darkCaster)){}
ChapterCharacterShadowPass::~ChapterCharacterShadowPass()=default;
void ChapterCharacterShadowPass::Update(std::span<const Matrix> frames,const Matrix& model,
    const std::array<float,3>& sunDirection,float strength){impl_->Update(frames,model,sunDirection,strength);}
void ChapterCharacterShadowPass::SetProjectionStrength(float strength){
    if(!std::isfinite(strength)||strength<0||strength>1)throw std::invalid_argument("character shadow strength is outside [0,1]");
    impl_->projection.intensity=strength;
}
ShadowProjectionStats ChapterCharacterShadowPass::Draw(const ShadowProjectionQuery& query){
    if(!impl_->ready)throw std::logic_error("character shadow mask has not been updated");
    ShadowProjectionStats result;std::string error;
    if(!impl_->backend.device().renderShadowProjection(*impl_->mask,impl_->projection,query,result,error))
        throw std::runtime_error(error);
    return result;
}
RenderTexturePixels ChapterCharacterShadowPass::CaptureMask()const{
    if(!impl_->ready)throw std::logic_error("character shadow mask has not been updated");
    if(!impl_->backend.device().resourceChangesAllowed())throw std::logic_error("character shadow capture requires an idle device");
    return impl_->mask->CapturePixels();
}
bool ChapterCharacterShadowPass::Ready()const{return impl_->ready;}
} // namespace pal4::portable
