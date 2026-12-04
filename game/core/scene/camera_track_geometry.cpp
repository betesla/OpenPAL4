#include "camera_track_geometry.h"
#include "core/math/game_vector_math.h"
#include "core/compat/rw_math_compat.h"
#include "rwbase.h"
#include "../../third_party/wine-pc24/asin.h"
#include <cmath>
#include <stdexcept>

namespace pal4::portable::detail {
namespace {
class CameraOrientationMath final:public pal4::ICameraTaskOrientationMath {
public:
    float Arcsine(float value) override {return pal4::wine_pc24::Asin(value);}
    float Arctangent2(float y,float x) override {
        volatile float result=static_cast<float>(std::atan2(static_cast<double>(y),static_cast<double>(x)));
        return result;
    }
};
}
CameraTrackGeometry::CameraTrackGeometry(){(void)math_.CalculateSquareRootTable();}
void CameraTrackGeometry::ClampDirection(pal4::CameraTaskVector& direction) {
    pal4::GameVector3 value{direction.x,direction.y,direction.z};
    if(value[0]==0 && value[1]==0 && value[2]==0)throw std::runtime_error("zero camera track direction");
    pal4::GameVectorMath::NormalizeAndClamp(value,math_);direction={value[0],value[1],value[2]};
}
void CameraTrackGeometry::Normalize(pal4::CameraTaskVector& value) {
    if(value.x==0 && value.y==0 && value.z==0)throw std::runtime_error("degenerate camera track basis");
    const pal4::portable::rw_math::Vector3 input{value.x,value.y,value.z};
    pal4::portable::rw_math::Vector3 output{};
    const auto result=pal4::portable::rw_math::Normalize(output,input);
    if(result.zero_length_error)throw std::runtime_error("degenerate camera track basis");
    value={output[0],output[1],output[2]};
}
pal4::CameraTaskQuaternion CameraTrackGeometry::ToQuaternion(const pal4::CameraTaskBasis& basis) {
    rw::Matrix matrix{};
    matrix.right=rw::makeV3d(basis.right.x,basis.right.y,basis.right.z);
    matrix.up=rw::makeV3d(basis.up.x,basis.up.y,basis.up.z);
    matrix.at=rw::makeV3d(basis.forward.x,basis.forward.y,basis.forward.z);
    const auto quaternion=matrix.getRotation(pal4::portable::rw_math::Sqrt,
                                             pal4::portable::rw_math::InvSqrt);
    return {quaternion.x,quaternion.y,quaternion.z,quaternion.w};
}
pal4::CameraTaskVector CameraTrackGeometry::ToEuler(const pal4::CameraTaskQuaternion& quaternion) {
    CameraOrientationMath math;
    pal4::CameraTaskVector result;(void)pal4::CameraTaskOrientation::ToEuler(quaternion,result,math);return result;
}
}
