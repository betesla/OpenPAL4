#pragma once
#include <cstdint>
namespace pal4::mods::input {
struct ControllerPolicy {
    bool attached{},modern{},invertX{},invertY{},preserveMode{},shortcuts{},wheel{},swap{};
    float sensitivity{120.f},run{.62f},fast{.88f};
    std::uint32_t cursorDelay{};
};
ControllerPolicy MountedController();
// Updated only on the player's input thread. Do not alter the platform build's
// default movement path for keyboard, virtual sticks, route players or tests.
struct ControllerLease {
    ControllerPolicy policy;
    bool connected{},guiding{};
    bool modern()const{return policy.attached && policy.modern && connected;}
    bool analog()const{return modern() && guiding;}
};
inline thread_local ControllerLease controllerLease;
}
