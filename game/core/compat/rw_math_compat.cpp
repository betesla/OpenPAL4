#include "core/compat/rw_math_compat.h"
#include "core/compat/rw_pc24_arithmetic.h"
#include <bit>
#include <cmath>
#include <limits>
#include "rwbase.h"

namespace pal4::portable::rw_math {
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
namespace {
using detail::RoundPc24;
float SquaredLength(const Vector3& value) noexcept {
    // 0x75E150/0x75E260: (x*x+y*y)+z*z with x87 PC24.
    const auto xx=RoundPc24(double(value[0])*double(value[0]));
    const auto yy=RoundPc24(double(value[1])*double(value[1]));
    const auto xy=RoundPc24(xx+yy);
    const auto zz=RoundPc24(double(value[2])*double(value[2]));
    return static_cast<float>(RoundPc24(xy+zz));
}
}
float Length(const Vector3& value) noexcept {return Sqrt(SquaredLength(value));}
NormalizeResult Normalize(Vector3& output,const Vector3& input) noexcept {
    const auto squared=SquaredLength(input);
    const float length=Sqrt(squared),inverse=InvSqrt(squared);
    for(std::size_t i=0;i<3;++i)output[i]=static_cast<float>(RoundPc24(double(input[i])*double(inverse)));
    return {length,length<=0.0f};
}
RotationQueryResult QueryRotation(const std::array<float,16>& matrix) noexcept {
    using detail::Pc24;
    const auto& m=matrix;
    const float trace=float(((Pc24(m[0])+Pc24(m[5]))+Pc24(m[10]))-Pc24(1.0));
    Vector3 skew{float(Pc24(m[6])-Pc24(m[9])),float(Pc24(m[8])-Pc24(m[2])),float(Pc24(m[1])-Pc24(m[4]))};
    const float length=Length(skew);
    RotationQueryResult result;
    if(length>0.0f){
        const auto reciprocal=Pc24(1.0)/Pc24(length);
        for(unsigned i=0;i<3;++i)result.axis[i]=float(Pc24(skew[i])*reciprocal);
    }
    // FPATAN retains its transcendental result before the PC24 multiply/store.
    // Do not narrow atan2 to float before multiplying the original constant.
    result.degrees=static_cast<float>(RoundPc24(std::atan2(double(length),double(trace))*double(std::bit_cast<float>(0x42652ee1u))));
    if(length<=std::bit_cast<float>(0x3c23d70au)&&trace<=0.0f){
        Vector3 axis{};
        if(m[0]>m[5]&&m[0]>m[10]){
            axis={float((Pc24(m[0])+Pc24(1.0))*Pc24(2.0)),float(Pc24(m[4])+Pc24(m[1])),float(Pc24(m[8])+Pc24(m[2]))};
        }else if(!(m[0]>m[5])&&m[5]>m[10]){
            axis={float(Pc24(m[4])+Pc24(m[1])),float((Pc24(m[5])+Pc24(1.0))*Pc24(2.0)),float(Pc24(m[9])+Pc24(m[6]))};
        }else{
            axis={float(Pc24(m[8])+Pc24(m[2])),float(Pc24(m[9])+Pc24(m[6])),float((Pc24(m[10])+Pc24(1.0))*Pc24(2.0))};
        }
        Normalize(result.axis,axis);
    }
    return result;
}
Vector3 TransformPoint(const std::array<float,16>& matrix,const Vector3& point) noexcept {
    Vector3 result{};
    for(std::size_t i=0;i<3;++i) {
        // Original active Intel SSE P4 backend 0x776E90, not x87 PC24.
        const float x=point[0]*matrix[i],y=point[1]*matrix[4+i],z=point[2]*matrix[8+i];
        result[i]=(z+y)+(x+matrix[12+i]);
    }
    return result;
}
std::array<float,4> TransformSphere(const std::array<float,16>& matrix,std::uint32_t flags,
    const std::array<float,4>& local) noexcept {
    const auto center=TransformPoint(matrix,{local[0],local[1],local[2]});
    float radius=local[3];
    if((flags&rw::Matrix::TYPEMASK)!=rw::Matrix::TYPEORTHONORMAL){
        float maximum=SquaredLength({matrix[0],matrix[1],matrix[2]});
        for(unsigned column=1;column<3;++column){const auto squared=SquaredLength({matrix[4*column],matrix[4*column+1],matrix[4*column+2]});if(squared>maximum)maximum=squared;}
        radius=static_cast<float>(RoundPc24(double(Sqrt(maximum))*double(radius)));
    }
    return {center[0],center[1],center[2],radius};
}
namespace {
rw::Matrix ToLibraryMatrix(const std::array<float,16>& matrix,std::uint32_t flags) noexcept {
    rw::Matrix result{};
    result.right={matrix[0],matrix[1],matrix[2]};
    result.up={matrix[4],matrix[5],matrix[6]};
    result.at={matrix[8],matrix[9],matrix[10]};
    result.pos={matrix[12],matrix[13],matrix[14]};
    result.flags=flags;
    return result;
}
}
std::uint32_t FrameMatrixFlags(const std::array<float,16>& matrix) noexcept {
    auto value=ToLibraryMatrix(matrix,0x20003u);
    // Original 0x817A10 tests normal and orthogonal <=0.01, determinant >=0.99.
    // Public optimize supplies the first two predicates; its identity bit is not
    // retained, and its independent partial type bits are never streamed here.
    rw::Matrix::Tolerance tolerance{std::bit_cast<float>(0x3c23d70au),std::bit_cast<float>(0x3c23d70au),0.0f};
    value.optimize(&tolerance);
    const float determinant=rw::dot(value.right,rw::cross(value.up,value.at));
    return (value.flags&3u)==3u && determinant>=std::bit_cast<float>(0x3f7d70a4u)?3u:0u;
}
std::optional<InverseResult> Inverse(const std::array<float,16>& matrix,std::uint32_t flags) noexcept {
    for(float value:matrix)if(!std::isfinite(value))return {};
    const auto source=ToLibraryMatrix(matrix,flags);
    rw::Matrix inverse{};
    if(!rw::Matrix::invert(&inverse,&source))return {};
    InverseResult result{{inverse.right.x,inverse.right.y,inverse.right.z,0.0f,
        inverse.up.x,inverse.up.y,inverse.up.z,0.0f,
        inverse.at.x,inverse.at.y,inverse.at.z,0.0f,
        inverse.pos.x,inverse.pos.y,inverse.pos.z,1.0f},inverse.flags};
    for(float value:result.matrix)if(!std::isfinite(value))return {};
    return result;
}
}
