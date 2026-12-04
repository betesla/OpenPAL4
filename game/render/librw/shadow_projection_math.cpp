#include "render/librw/librw_shadow_projection_math.h"
#include "core/compat/rw_math_compat.h"
#include <rw.h>
#include <stdexcept>
namespace pal4::graphics {
namespace {
rw::Matrix Matrix(const std::array<float,16>& m){
    rw::Matrix r{};r.right={m[0],m[1],m[2]};r.up={m[4],m[5],m[6]};r.at={m[8],m[9],m[10]};r.pos={m[12],m[13],m[14]};return r;
}
std::array<float,16> Values(const rw::Matrix& m){return {m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1};}
class Math final:public portable::ShadowProjectionMath {
    std::array<float,16> Inverse(const std::array<float,16>& m,std::uint32_t flags)override{
        const auto out=portable::rw_math::Inverse(m,flags);if(!out)throw std::logic_error("shadow projection matrix inverse unavailable");return out->matrix;
    }
    void Scale(std::array<float,16>& m,const std::array<float,3>& s)override{auto v=Matrix(m);const rw::V3d a{s[0],s[1],s[2]};v.scale(&a,rw::COMBINEPOSTCONCAT);m=Values(v);}
    void Translate(std::array<float,16>& m,const std::array<float,3>& s)override{auto v=Matrix(m);const rw::V3d a{s[0],s[1],s[2]};v.translate(&a,rw::COMBINEPOSTCONCAT);m=Values(v);}
    void Transform(std::array<std::array<float,3>,3>& out,const std::array<std::array<float,3>,3>& in,const std::array<float,16>& m)override{
        for(unsigned i=0;i<3;++i)out[i]=portable::rw_math::TransformPoint(m,in[i]);
    }
};
}
std::unique_ptr<portable::ShadowProjectionMath> CreateLibrwShadowProjectionMath(){return std::make_unique<Math>();}
}
