#pragma once
#include <array>
#include <span>
#include <stdexcept>

namespace pal4::portable {
// Transfer local HAnim values, not native addresses/keys, into a synchronous
// instance layer. Only rotations may be published; never mutate ANM history.
struct LocalJoint {
    int id{},parent{};
    std::array<float,3> t{};
    std::array<float,4> q{};
};
struct LocalPoseScope {
    using Filter=void(*)(void*,std::span<LocalJoint>);
    inline static thread_local LocalPoseScope* current{};
    LocalPoseScope* previous;
    const void* source;
    void* state;
    Filter filter;
    bool consumed{};
    LocalPoseScope(const void* model,void* data,Filter fn) noexcept
        :previous(current),source(model),state(data),filter(fn){ current=this; }
    LocalPoseScope(const LocalPoseScope&)=delete;
    LocalPoseScope& operator=(const LocalPoseScope&)=delete;
    ~LocalPoseScope(){current=previous;}
    static LocalPoseScope* match(const void* model) noexcept {
        return current && model && current->source==model && !current->consumed ? current : nullptr;
    }
    void evaluate(std::span<LocalJoint> joints){
        if(consumed || !filter)throw std::logic_error("Unexpected pose scope reuse");
        consumed=true;
        filter(state,joints);
    }
};
} // namespace pal4::portable
