#pragma once

#include <bit>
#include <cstdint>

namespace pal4::detail {

// x87 PC24 keeps an extended exponent but rounds every arithmetic result to
// a 24-bit significand.
inline double RoundPc24(double value) noexcept {
    auto bits = std::bit_cast<std::uint64_t>(value);
    if ((bits & 0x7ff0000000000000ull) != 0x7ff0000000000000ull)
        bits = (bits + 0x0fffffffull + ((bits >> 29u) & 1ull)) &
               ~0x1fffffffull;
    return std::bit_cast<double>(bits);
}

class Pc24 final {
public:
    explicit Pc24(double value) noexcept : value_(RoundPc24(value)) {}
    explicit operator float() const noexcept {
        return static_cast<float>(value_);
    }

    friend Pc24 operator+(Pc24 a, Pc24 b) noexcept {
        return Arithmetic(a, b, a.value_ + b.value_);
    }
    friend Pc24 operator-(Pc24 a, Pc24 b) noexcept {
        return Arithmetic(a, b, a.value_ - b.value_);
    }
    friend Pc24 operator*(Pc24 a, Pc24 b) noexcept {
        return Arithmetic(a, b, a.value_ * b.value_);
    }
    friend Pc24 operator/(Pc24 a, Pc24 b) noexcept {
        return Arithmetic(a, b, a.value_ / b.value_);
    }
    friend Pc24 operator-(Pc24 value) noexcept {
        return Pc24(-value.value_);
    }

private:
    static bool Nan(std::uint64_t bits) noexcept {
        return (bits & 0x7ff0000000000000ull) == 0x7ff0000000000000ull &&
               (bits & 0x000fffffffffffffull) != 0;
    }
    static Pc24 Arithmetic(Pc24 a, Pc24 b, double result) noexcept {
        if (!Nan(std::bit_cast<std::uint64_t>(result))) return Pc24(result);
        const auto first = std::bit_cast<std::uint64_t>(a.value_);
        const auto second = std::bit_cast<std::uint64_t>(b.value_);
        const bool first_nan = Nan(first);
        const bool second_nan = Nan(second);
        std::uint64_t bits = 0xfff8000000000000ull;
        if (first_nan || second_nan) {
            if (first_nan && second_nan) {
                const auto first_payload = first & 0x7fffffffffffffffull;
                const auto second_payload = second & 0x7fffffffffffffffull;
                bits = first_payload > second_payload ? first
                     : second_payload > first_payload ? second : first & second;
            } else {
                bits = first_nan ? first : second;
            }
            bits |= 0x0008000000000000ull;
        }
        return Pc24(std::bit_cast<double>(bits));
    }
    double value_;
};

}  // namespace pal4::detail
