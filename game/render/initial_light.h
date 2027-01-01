#pragma once
#include "render/directional_light.h"

namespace pal4::portable {
// Synchronous SDL surface creation; the window adapters keep their existing
// signatures and a lighting package never modifies saved player preferences.
class InitialLight final {
    inline static thread_local const DirectionalLight* current_=nullptr;
    const DirectionalLight value_;
    const DirectionalLight* previous_;
public:
    explicit InitialLight(DirectionalLight value):value_(value),previous_(current_){current_=&value_;}
    InitialLight(const InitialLight&)=delete;
    InitialLight& operator=(const InitialLight&)=delete;
    ~InitialLight(){current_=previous_;}
    static const DirectionalLight* Current()noexcept{return current_;}
};
}
