#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <iosfwd>
namespace pal4::portable {
// PAL4's effect-system random singleton, distinct from the shared CRT stream.
// Owns the original two-word game state and delegates every draw to EffectRandom.
class EffectRangeRandom final {
public:
    using TimeSource=std::function<std::uint32_t()>;
    explicit EffectRangeRandom(std::uint32_t seed=0,TimeSource time={});
    ~EffectRangeRandom();
    EffectRangeRandom(const EffectRangeRandom&)=delete;
    EffectRangeRandom& operator=(const EffectRangeRandom&)=delete;
    double NextRange(float minimum,float maximum);
    std::uint32_t State()const;
    std::uint64_t Draws()const;
    void WriteReport(std::ostream&)const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
