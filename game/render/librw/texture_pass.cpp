#include "texture_pass.h"
#include "render_state_scope.h"
#include "core/scene/camera_texture_pass.h"
#include <stdexcept>

namespace pal4::graphics {
namespace {
class Pass final:public ICameraTexturePassRuntime {
    // Logical call-local identities bridge the shared 32-bit field boundary.
    // They are never host pointers or a second resource/memory implementation.
    static constexpr std::uint32_t firstId=0x100,secondId=0x200,cameraId=0x1000;
    rw::Camera& camera_;
    TexturePassRaster first_,second_;
    rw::Raster *savedColor_,*savedDepth_;
    bool active_{},sampleCenters_;
    TexturePassRaster Lookup(std::uint32_t id){
        if(id==firstId)return first_;
        if(id==secondId)return second_;
        throw std::logic_error("camera texture pass: unknown surface identity");
    }
public:
    Pass(rw::Camera& camera,TexturePassRaster first,TexturePassRaster second,bool centers)
        :camera_(camera),first_(first),second_(second),savedColor_(camera.frameBuffer),
         savedDepth_(camera.zBuffer),sampleCenters_(centers){}
    ~Pass(){
        if(active_)camera_.endUpdate();
        camera_.frameBuffer=savedColor_;camera_.zBuffer=savedDepth_;
    }
    void Run(bool repeated,std::uint32_t iterations){
        if(repeated)(void)CameraTexturePass::RenderToTextureRepeated(firstId,secondId,cameraId,iterations,*this);
        else (void)CameraTexturePass::RenderToTexture(firstId,secondId,cameraId,*this);
    }
    std::uint32_t CreateRaster(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{
        throw std::logic_error("camera texture pass: resource allocation belongs to backend");
    }
    std::int32_t ReadSignedWord(std::uint32_t address)override{
        if(address==firstId+12)return first_.color->width;
        if(address==secondId+12)return second_.color->width;
        throw std::logic_error("camera texture pass: unsupported integer field");
    }
    float ReadFloat(std::uint32_t address)override{
        if(address==cameraId+132)return camera_.farPlane;
        throw std::logic_error("camera texture pass: unsupported float field");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{
        if(address!=cameraId+96 || active_)throw std::logic_error("camera texture pass: invalid target change");
        const auto target=value?Lookup(value):TexturePassRaster{};
        camera_.frameBuffer=target.color;camera_.zBuffer=target.depth;
    }
    std::uint32_t BeginUpdate(std::uint32_t camera)override{
        if(camera!=cameraId || active_ || !camera_.frameBuffer)throw std::logic_error("camera texture pass: invalid begin");
        camera_.beginUpdate();active_=true;return cameraId;
    }
    void EndUpdate(std::uint32_t camera)override{
        if(camera!=cameraId || !active_)throw std::logic_error("camera texture pass: invalid end");
        camera_.endUpdate();active_=false;
    }
    std::uint32_t SetDeviceState(std::uint32_t state,std::uint32_t value)override{
        switch(state){
        case 1:rw::SetRenderStatePtr(rw::TEXTURERASTER,Lookup(value).color);break;
        case 6:rw::SetRenderState(rw::ZTESTENABLE,value);break;
        case 8:rw::SetRenderState(rw::ZWRITEENABLE,value);break;
        case 9:
            if(value!=2)throw std::logic_error("camera texture pass: unsupported filter");
            rw::SetRenderState(rw::TEXTUREFILTER,rw::Texture::LINEAR);break;
        case 10:rw::SetRenderState(rw::SRCBLEND,value);break;
        case 11:rw::SetRenderState(rw::DESTBLEND,value);break;
        default:throw std::logic_error("camera texture pass: unsupported render state");
        }
        return 1;
    }
    float DeviceDepth()override{return rw::im2d::GetFarZ();}
    void DrawTexturedQuad(std::uint32_t primitive,const std::array<CameraTextureVertex,4>& source,std::uint32_t count)override{
        if(primitive!=4 || count!=4 || !active_)throw std::logic_error("camera texture pass: invalid quad");
        std::array<rw::gl3::Im2DVertex,4> vertices{};
        for(std::size_t i=0;i<source.size();++i){
            const auto& in=source[i];auto& out=vertices[i];
            const float offset=sampleCenters_?.5f:0.f;
            // Im2D uses its own screen transform, not Camera::devProj.
            // Keep GL full-target edge coverage and translate D3D9 integer
            // sample centers in UV space; translating geometry loses the
            // upper row at the GL edge inclusion boundary.
            out.setScreenX(in.x);out.setScreenY(in.y);
            out.setScreenZ(in.z);out.setRecipCameraZ(in.reciprocal_w);
            out.setColor((in.color>>16)&255,(in.color>>8)&255,in.color&255,(in.color>>24)&255);
            out.setU(in.u-offset/camera_.frameBuffer->width,in.reciprocal_w);
            out.setV(in.v-offset/camera_.frameBuffer->height,in.reciprocal_w);
        }
        rw::im2d::RenderPrimitive(rw::PRIMTYPETRISTRIP,vertices.data(),4);
    }
};
}
void RenderLibrwTexturePass(rw::Camera& camera,TexturePassRaster first,TexturePassRaster second,
                           bool repeated,rw::uint32 iterations,bool centers){
    RenderStateScope restore;
    AdditiveEquation equation;
    const auto fog=rw::GetRenderState(rw::FOGENABLE);
    struct FogRestore {rw::uint32 value;~FogRestore(){rw::SetRenderState(rw::FOGENABLE,value);}} fogRestore{fog};
    // Captured original Q01 auxiliary-camera draws 42..46: wrap, linear,
    // no fog, alpha GREATER/ref0, SRC=ONE/DEST=ZERO set by the shared pass.
    rw::SetRenderState(rw::TEXTUREADDRESS,rw::Texture::WRAP);
    rw::SetRenderState(rw::VERTEXALPHA,1);rw::SetRenderState(rw::CULLMODE,rw::CULLBACK);
    rw::SetRenderState(rw::FOGENABLE,0);rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAGREATER);
    rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::GSALPHATEST,0);
    Pass pass(camera,first,second,centers);pass.Run(repeated,iterations);
}
}
