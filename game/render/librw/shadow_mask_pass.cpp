#include "shadow_mask_pass.h"
#include "render_state_scope.h"
#include "core/scene/camera_scene_frame.h"
#include <stdexcept>
namespace pal4::graphics {
namespace {
class Pass final:public ICameraSceneFrameRuntime {
    rw::Camera& camera_;
    const std::function<void()> &begin_,&end_,&draw_;
    bool active_{};
    static constexpr std::uint32_t cameraId=0x1000,rasterId=0x2000,clumpId=0x3000;
public:
    Pass(rw::Camera& camera,const std::function<void()>& begin,const std::function<void()>& end,const std::function<void()>& draw)
        :camera_(camera),begin_(begin),end_(end),draw_(draw){}
    ~Pass(){if(active_)end_();}
    void Run(){(void)CameraSceneFrame::RenderInternal(cameraId,clumpId,true,0,0,*this);}
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==cameraId+96)return rasterId;
        throw std::logic_error("shadow mask: unknown camera field");
    }
    std::int32_t ReadSignedWord(std::uint32_t address)override{
        if(address==rasterId+12)return camera_.frameBuffer->width;
        if(address==rasterId+16)return camera_.frameBuffer->height;
        throw std::logic_error("shadow mask: unknown raster field");
    }
    float ReadFloat(std::uint32_t address)override{
        if(address==cameraId+128)return camera_.nearPlane;
        throw std::logic_error("shadow mask: unknown near clip field");
    }
    float DeviceDepth()override{return rw::im2d::GetNearZ();}
    void ClearCamera(std::uint32_t camera,const std::array<std::uint8_t,4>& rgba,std::uint32_t flags)override{
        if(camera!=cameraId || flags!=3)throw std::logic_error("shadow mask: invalid clear");
        rw::RGBA color{rgba[0],rgba[1],rgba[2],rgba[3]};camera_.clear(&color,rw::Camera::CLEARIMAGE|rw::Camera::CLEARZ);
    }
    std::uint32_t BeginUpdate(std::uint32_t camera)override{
        if(camera!=cameraId || active_)throw std::logic_error("shadow mask: invalid begin");
        begin_();active_=true;return cameraId;
    }
    void InvokeCallback(std::uint32_t,std::uint32_t)override{throw std::logic_error("shadow mask: unsupported external callback");}
    void RenderClump(std::uint32_t clump)override{
        if(clump!=clumpId)throw std::logic_error("shadow mask: unknown actor");
        draw_();
    }
    void EndUpdate(std::uint32_t camera)override{
        if(camera!=cameraId || !active_)throw std::logic_error("shadow mask: invalid end");
        end_();active_=false;
    }
    std::uint32_t SetDeviceState(std::uint32_t state,std::uint32_t value)override{
        switch(state){
        case 1:if(value)throw std::logic_error("shadow mask: unexpected quad texture");rw::SetRenderStatePtr(rw::TEXTURERASTER,nullptr);break;
        case 6:rw::SetRenderState(rw::ZTESTENABLE,value);break;
        case 8:rw::SetRenderState(rw::ZWRITEENABLE,value);break;
        case 10:rw::SetRenderState(rw::SRCBLEND,value);break;
        case 11:rw::SetRenderState(rw::DESTBLEND,value);break;
        case 12:rw::SetRenderState(rw::VERTEXALPHA,value);break;
        default:throw std::logic_error("shadow mask: unknown render state");
        }return 1;
    }
    void DrawScreenQuad(std::uint32_t primitive,const std::array<CameraScreenVertex,4>& source,std::uint32_t count)override{
        if(primitive!=4 || count!=4 || !active_)throw std::logic_error("shadow mask: invalid inversion quad");
        std::array<rw::gl3::Im2DVertex,4> vertices{};
        for(std::size_t i=0;i<vertices.size();++i){const auto& in=source[i];auto& out=vertices[i];
            out.setScreenX(in.x);out.setScreenY(in.y);out.setScreenZ(in.z);out.setRecipCameraZ(in.reciprocal_w);
            out.setColor((in.color>>16)&255,(in.color>>8)&255,in.color&255,(in.color>>24)&255);out.setU(0,in.reciprocal_w);out.setV(0,in.reciprocal_w);
        }
        rw::im2d::RenderPrimitive(rw::PRIMTYPETRISTRIP,vertices.data(),4);
    }
};
}
void RenderLibrwShadowMask(rw::Camera& camera,const std::function<void()>& begin,
                         const std::function<void()>& end,const std::function<void()>& draw){
    RenderStateScope restore;
    AdditiveEquation equation;
    const auto fog=rw::GetRenderState(rw::FOGENABLE);
    struct FogRestore {rw::uint32 value;~FogRestore(){rw::SetRenderState(rw::FOGENABLE,value);}} fogRestore{fog};
    // Same ordinary shadow-mask render state captured from the original Q01 pass.
    rw::SetRenderState(rw::FOGENABLE,0);rw::SetRenderState(rw::ZTESTENABLE,0);rw::SetRenderState(rw::ZWRITEENABLE,0);
    rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);
    rw::SetRenderState(rw::VERTEXALPHA,1);rw::SetRenderState(rw::CULLMODE,rw::CULLBACK);
    rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAGREATER);rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::GSALPHATEST,0);
    Pass pass(camera,begin,end,draw);pass.Run();
}
}
