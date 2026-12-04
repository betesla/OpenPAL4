#include "core/effects/shadow_projection.h"
#include "core/scene/camera_collision_render.h"
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
namespace {void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}}
struct ShadowProjection::Impl final:pal4::ICameraCollisionRenderRuntime {
    static constexpr std::uint32_t camera=0x1000,frame=0x2000,world=0x3000,box=0x4000,triangle=0x5000,points=0x6000;
    ShadowProjectionMath& math;ShadowProjectionSink& sink;ShadowProjectionQuery query;
    const ShadowProjectionInput* input{};const ShadowProjectionTriangle* hit{};
    std::array<pal4::CollisionImmediateVertex,1500> vertices{};std::uint32_t count{};
    bool busy{},failed{};
    Impl(ShadowProjectionMath& m,ShadowProjectionSink& s,ShadowProjectionQuery q):math(m),sink(s),query(std::move(q)){
        Require(bool(query),"shadow projection requires actual world BOX query");
    }
    std::uint32_t ReadWord(std::uint32_t p)override{
        if(p==camera+4)return frame;
        if(p>=triangle+28 && p<triangle+40 && p%4==0){Require(hit!=nullptr,"shadow triangle not active");return points+16*((p-triangle-28)/4);}
        throw std::logic_error("foreign shadow projection word");
    }
    float ReadFloat(std::uint32_t p)override{
        Require(input!=nullptr,"shadow projection input not active");
        if(p==camera+104)return input->view_window;
        // RwFrame modelling starts at+16: frame+48 is matrix.at, not pos.
        // The shared callback dots the triangle normal with this direction.
        if(p>=frame+48 && p<frame+60 && p%4==0)return input->camera_world[8+(p-frame-48)/4];
        if(p>=triangle && p<triangle+12 && p%4==0){Require(hit!=nullptr,"shadow normal not active");return hit->normal[(p-triangle)/4];}
        if(p>=points && p<points+48 && p%4==0){Require(hit!=nullptr && (p-points)%16<12,"shadow vertex not active");return hit->vertices[(p-points)/16][((p-points)%16)/4];}
        throw std::logic_error("foreign shadow projection float");
    }
    std::int32_t Ftol(double v)override{
        if(!std::isfinite(v)||v<-2147483648.0||v>=2147483648.0)return std::numeric_limits<std::int32_t>::min();
        return static_cast<std::int32_t>(v);
    }
    std::uint32_t SetDeviceState(std::uint32_t s,std::uint32_t v)override{return sink.SetDeviceState(s,v);}
    void SetupTransformMatrix(std::array<float,16>& out,std::uint32_t p)override{
        Require(p==frame+16,"foreign shadow inverse source");out=math.Inverse(input->camera_world,input->matrix_flags);
    }
    void ScaleMatrix(std::array<float,16>& out,const std::array<float,3>& v,std::uint32_t mode)override{
        Require(mode==2,"shadow scale combine mode");math.Scale(out,v);
    }
    void TranslateMatrix(std::array<float,16>& out,const std::array<float,3>& v,std::uint32_t mode)override{
        Require(mode==2,"shadow translate combine mode");math.Translate(out,v);
    }
    void TraverseIntersections(std::uint32_t w,std::uint32_t b,std::uint32_t callback,pal4::CollisionRenderContext& context)override{
        Require(w==world && b==box && callback==0x5fe270,"foreign shadow query roles");
        query(input->box,[&](const ShadowProjectionTriangle& value){
            for(float v:value.normal)Require(std::isfinite(v),"shadow query normal nonfinite");
            for(const auto& vertex:value.vertices)for(float v:vertex)Require(std::isfinite(v),"shadow query vertex nonfinite");
            Require(hit==nullptr,"reentrant shadow query callback");hit=&value;
            struct Reset{const ShadowProjectionTriangle*& p;~Reset(){p=nullptr;}} reset{hit};
            (void)pal4::CameraCollisionRender::RenderGeometry(box,world,triangle,0,context,*this);
        });
    }
    std::uint32_t VertexCount()override{return count;}
    void SetVertexCount(std::uint32_t v)override{Require(v<=vertices.size(),"shadow vertex count exceeds original batch");count=v;}
    void SetStatistic(std::uint32_t v)override{sink.Statistic(v);}
    std::uint32_t TransformVertices(std::uint32_t n,std::uint32_t matrix,std::uint32_t flags)override{
        Require(matrix==0 && flags==25 && n==count && n<=vertices.size(),"shadow transform binding mismatch");
        return sink.Transform(std::span(vertices).first(n),flags);
    }
    void RenderPrimitive(std::uint32_t v)override{sink.Draw(v);}
    void EndPrimitive()override{sink.End();}
    void TransformPoints(std::array<std::array<float,3>,3>& out,const std::array<std::array<float,3>,3>& in,const std::array<float,16>& matrix)override{math.Transform(out,in,matrix);}
    std::uint32_t GetRenderState(std::uint32_t s)override{return sink.GetRenderState(s);}
    void SetRenderState(std::uint32_t s,std::uint32_t v)override{sink.SetRenderState(s,v);}
    void WriteVertex(std::uint32_t i,const pal4::CollisionImmediateVertex& v)override{vertices.at(i)=v;}
};
ShadowProjection::ShadowProjection(ShadowProjectionMath& m,ShadowProjectionSink& s,ShadowProjectionQuery q):impl_(std::make_unique<Impl>(m,s,std::move(q))){}
ShadowProjection::~ShadowProjection()=default;
void ShadowProjection::Render(const ShadowProjectionInput& value){
    auto& s=*impl_;Require(!s.busy&&!s.failed,"shadow projection reentrant or failed");
    for(float v:value.camera_world)Require(std::isfinite(v),"shadow camera matrix nonfinite");
    Require(std::isfinite(value.view_window)&&value.view_window>0&&std::isfinite(value.intensity),"shadow projection parameters invalid");
    for(unsigned i=0;i<3;++i)Require(std::isfinite(value.box.minimum[i])&&std::isfinite(value.box.maximum[i])&&value.box.minimum[i]<=value.box.maximum[i],"shadow query box invalid");
    s.busy=true;s.input=&value;
    struct Reset{Impl& s;~Reset(){s.input=nullptr;s.hit=nullptr;s.busy=false;}} reset{s};
    try{(void)pal4::CameraCollisionRender::RenderWorld(Impl::camera,1,Impl::world,Impl::box,value.intensity,0,value.mode,s);}
    catch(...){s.failed=true;throw;}
}
bool ShadowProjection::Failed()const{return impl_->failed;}
} // namespace pal4::portable
