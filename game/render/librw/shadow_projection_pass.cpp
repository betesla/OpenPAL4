#include "shadow_projection_pass.h"
#include "core/scene/camera_collision_render.h"
#include "render/librw/librw_shadow_projection_math.h"
#include "render_state_scope.h"
#include <cmath>
#include <stdexcept>
#include <vector>
namespace pal4::graphics {
namespace {
void Require(bool v,const char* message){if(!v)throw std::logic_error(message);}
void CheckGl(const char* stage){const auto code=glGetError();if(code!=GL_NO_ERROR)throw std::runtime_error(std::string("librw shadow projection ")+stage+": GL error "+std::to_string(code));}
class Sink final:public portable::ShadowProjectionSink {
    rw::Raster& mask;
    std::vector<rw::gl3::Im3DVertex> vertices;
    bool transformed{},drawn{};
public:
    portable::ShadowProjectionStats stats;
    explicit Sink(rw::Raster& raster):mask(raster){vertices.reserve(1500);}
    ~Sink(){if(transformed)rw::im3d::End();}
    std::uint32_t SetDeviceState(std::uint32_t s,std::uint32_t v)override{
        switch(s){
        case 1:Require(v==1,"shadow projection mask role");
            // A previously unused stage has zero sampler preferences. The
            // public texture-raster API normalizes them before GL binding.
            Require(rw::gl3::setTextureRaster(0,&mask)!=0,"shadow projection mask binding");break;
        case 2:Require(v==3,"shadow projection clamp addressing");rw::SetRenderState(rw::TEXTUREADDRESS,rw::Texture::CLAMP);break;
        case 8:rw::SetRenderState(rw::ZWRITEENABLE,v);break;
        case 9:Require(v==2,"shadow projection linear filtering");rw::SetRenderState(rw::TEXTUREFILTER,rw::Texture::LINEAR);break;
        case 10:rw::SetRenderState(rw::SRCBLEND,v);break;
        case 11:rw::SetRenderState(rw::DESTBLEND,v);break;
        case 12:rw::SetRenderState(rw::VERTEXALPHA,v);break;
        default:throw std::logic_error("unknown shadow projection device state");
        }
        return 1;
    }
    bool Transform(std::span<const pal4::CollisionImmediateVertex> source,std::uint32_t flags)override{
        Require(!transformed&&!source.empty()&&source.size()<=1500&&source.size()%3==0&&flags==25,"invalid shadow projection batch");
        for(const auto& v:source)Require(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::isfinite(v.u)&&std::isfinite(v.v),"shadow projection nonfinite vertex");
        vertices.resize(source.size());
        for(std::size_t i=0;i<source.size();++i){const auto& in=source[i];auto& out=vertices[i];
            out.position={in.x,in.y,in.z};out.normal={0,0,0};out.setColor((in.color>>16)&255,(in.color>>8)&255,in.color&255,(in.color>>24)&255);out.u=in.u;out.v=in.v;
        }
        CheckGl("before transform");
        rw::im3d::Transform(vertices.data(),static_cast<rw::int32>(vertices.size()),nullptr,flags);transformed=true;drawn=false;CheckGl("transform");return true;
    }
    void Draw(std::uint32_t primitive)override{
        Require(transformed&&!drawn&&primitive==3,"shadow projection primitive binding");
        rw::im3d::RenderPrimitive(rw::PRIMTYPETRILIST);drawn=true;CheckGl("draw");++stats.batches;stats.vertices+=static_cast<std::uint32_t>(vertices.size());
    }
    void End()override{Require(transformed&&drawn,"shadow projection end without draw");rw::im3d::End();transformed=false;}
    std::uint32_t GetRenderState(std::uint32_t s)override{Require(s==28,"shadow projection fog getter");return rw::GetRenderState(rw::FOGENABLE);}
    void SetRenderState(std::uint32_t s,std::uint32_t v)override{Require(s==28,"shadow projection fog setter");rw::SetRenderState(rw::FOGENABLE,v);}
    void Statistic(std::uint32_t v)override{stats.triangles=v;}
};
}
portable::ShadowProjectionStats RenderLibrwShadowProjection(rw::Raster& mask,
    const portable::ShadowProjectionInput& input,const portable::ShadowProjectionQuery& query){
    Require(rw::engine->currentCamera!=nullptr,"shadow projection requires active main camera");
    RenderStateScope states;AdditiveEquation equation;
    struct Restore {
        rw::uint32 fog=rw::GetRenderState(rw::FOGENABLE);
        rw::gl3::Shader* shader=rw::gl3::im3dOverrideShader;
        ~Restore(){rw::SetRenderState(rw::FOGENABLE,fog);rw::gl3::im3dOverrideShader=shader;}
    } restore;
    // The original fixed-function Im3D path uses vertex color and mask only.
    // Consume librw's existing shader; a prior material override is not ours.
    rw::gl3::im3dOverrideShader=nullptr;
    Sink sink(mask);auto math=CreateLibrwShadowProjectionMath();
    portable::ShadowProjection pass(*math,sink,query);pass.Render(input);return sink.stats;
}
}
