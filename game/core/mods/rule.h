#pragma once

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>

// Game code sees values, never package IDs, VM pointers or JSON. The game
// thread installs a dispatcher while an application lease is active. A failed
// decision leaves every output intact; it cannot replay the caller's reads.
namespace pal4::mods::rules {
struct Input {
    const char* name;
    double value;
    template<class T> requires std::is_arithmetic_v<T>
    constexpr Input(const char* key,T v) : name(key),value(static_cast<double>(v)) {}
};
struct Output {
    const char* name;
    double& value;
    double low=-std::numeric_limits<float>::max();
    double high=std::numeric_limits<float>::max();
    bool integral=false;
};
struct Dispatcher {
    bool (*bound)(std::string_view) noexcept;
    bool (*decide)(std::string_view,std::string_view,std::span<const Input>,std::span<const Output>) noexcept;
};
inline thread_local Dispatcher dispatch{};
inline bool bound(std::string_view api) noexcept {
    return dispatch.bound && dispatch.bound(api);
}
inline bool decide(std::string_view api,std::string_view method,
                   std::initializer_list<Input> input,std::initializer_list<Output> output) noexcept {
    return bound(api) && dispatch.decide(api,method,input,output);
}
} // namespace pal4::mods::rules
