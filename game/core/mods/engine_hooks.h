#pragma once
#include <cstdint>
#include <string_view>

namespace pal4::mods {
// Compiled sites only. No loader, VM headers or mod library link in gameplay.
enum class EnginePoint : unsigned { MoveSpeed, WaitMs, UiAction, Count };
struct EngineSite {
    const char* key;
    const char* unit;
    std::int32_t low, high;
};
inline constexpr EngineSite engine_sites[] = {
    {"@engine/player::moveSpeed(i32)->i32", "world units/s x 1000", 0, 10000000},
    {"@engine/script::waitMs(i32)->i32", "ms", 0, 3600000},
    {"@engine/ui::action(i32)->i32", "payload", INT32_MIN, INT32_MAX}
};
static_assert(sizeof(engine_sites)/sizeof(EngineSite)==static_cast<unsigned>(EnginePoint::Count));
using EngineDispatch = std::int32_t(*)(EnginePoint,std::int32_t) noexcept;
inline thread_local EngineDispatch dispatchEngine{};

inline std::int32_t EngineInt(EnginePoint point,std::int32_t value) noexcept {
    if (!dispatchEngine || point >= EnginePoint::Count) return value;
    const auto& site=engine_sites[static_cast<unsigned>(point)];
    if (value<site.low || value>site.high) return value;
    const auto result=dispatchEngine(point,value);
    return result<site.low || result>site.high ? value : result;
}

// Preserve sub-millisecond precision for absent, identity and failed hooks.
template<EnginePoint Point, class Number>
Number EngineMilli(Number original) noexcept {
    static_assert(Point==EnginePoint::MoveSpeed || Point==EnginePoint::WaitMs);
    if (!dispatchEngine) return original;
    const double scaled=static_cast<double>(original)*1000.;
    if (!(scaled>=0 && scaled<=engine_sites[static_cast<unsigned>(Point)].high)) return original;
    const auto input=static_cast<std::int32_t>(scaled+.5);
    const auto result=EngineInt(Point,input);
    return result==input ? original : static_cast<Number>(result/1000.);
}
} // namespace pal4::mods
