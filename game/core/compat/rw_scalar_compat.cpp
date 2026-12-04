#include "core/compat/rw_math_compat.h"
#include "rw_math_tables.h"
#include "../../third_party/fdlibm/acosf.h"
#include "../../third_party/fdlibm/sin_kernel.h"
#include <bit>
#include <limits>
namespace pal4::portable::rw_math {
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
float Sqrt(float value) noexcept {
    auto bits=std::bit_cast<std::uint32_t>(value);
    if(bits) {
        bits+=0x800u;
        bits=detail::sqrt_table[(bits>>12)&0xfffu]+((bits>>1)&0x3fc00000u);
    }
    return std::bit_cast<float>(bits);
}
float InvSqrt(float value) noexcept {
    auto bits=std::bit_cast<std::uint32_t>(value);
    if(bits) {
        bits+=0x800u;
        bits=detail::inverse_table[(bits>>12)&0xfffu]+(((~bits)>>1)&0x3fc00000u);
    }
    return std::bit_cast<float>(bits);
}
float Acos(float value) noexcept {return pal4_fdlibm::Acos<Sqrt>(value);}
float HAnimSin(float value) noexcept {return pal4_fdlibm::SinKernel(value);}
} // namespace pal4::portable::rw_math
