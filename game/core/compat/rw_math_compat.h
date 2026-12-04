#pragma once
#include <array>
#include <cstdint>
#include <optional>
namespace pal4::portable::rw_math {
using Vector3 = std::array<float,3>;
struct NormalizeResult { float length{}; bool zero_length_error{}; };
// Limited compatibility boundary authorized 2026-11-05. IEEE binary32,
// round-to-nearest, no contraction/fast-math; independent of SDK engine lifetime.
float Sqrt(float value) noexcept;
float InvSqrt(float value) noexcept;
// Licensed fdlibm float acos with the verified scalar square-root operand.
float Acos(float value) noexcept;
// HAnim's reduced polynomial on its interpolation angles, not full-range sin.
// Uses the licensed fdlibm zero-tail kernel with binary32 intermediates.
float HAnimSin(float value) noexcept;
float Length(const Vector3& value) noexcept;
NormalizeResult Normalize(Vector3& output, const Vector3& input) noexcept;
struct RotationQueryResult { Vector3 axis{}; float degrees{}; };
// Numeric axis/angle portion of the SDK query, not its center-of-rotation API.
// LocalFloat consumes axis.y and degrees. Raw results retain SDK degeneracies;
// resource callers must validate finite inputs/results before accepting them.
RotationQueryResult QueryRotation(const std::array<float,16>& matrix) noexcept;
Vector3 TransformPoint(const std::array<float,16>& matrix,const Vector3& point) noexcept;
// Numeric sphere transform only; native object/cache/lifecycle remain in librw.
// Uses the supplied original matrix type flags, table sqrt and PC24 arithmetic.
std::array<float,4> TransformSphere(const std::array<float,16>& matrix,std::uint32_t flags,
    const std::array<float,4>& local) noexcept;
// FrameListStreamRead derives flags from numbers; streamed matflag is ignored.
std::uint32_t FrameMatrixFlags(const std::array<float,16>& matrix) noexcept;
struct InverseResult { std::array<float,16> matrix{}; std::uint32_t flags{}; };
// Public librw inverse with verified PAL4 PC24 arithmetic, including the generic
// branch. Non-finite inputs/results reject; +0/-0 determinant behavior is kept.
std::optional<InverseResult> Inverse(const std::array<float,16>& matrix,std::uint32_t flags) noexcept;
}
