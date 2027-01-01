#pragma once
#include <stdexcept>

namespace pal4::presentation {
// Portable device defaults, used only without an installed player profile.
struct ClockPolicy {
    unsigned stepMs{17}, maxFrameMs{150}, sliceMs{50}, fastSteps{10};
    void Validate() const {
        if(!stepMs || stepMs>sliceMs || sliceMs<5 || sliceMs>50 ||
           maxFrameMs<sliceMs || maxFrameMs>150 || !fastSteps || fastSteps>10)
            throw std::invalid_argument("presentation: clock exceeds device budget");
    }
};

// A player owns its clock on the simulation thread. An editor preview can
// scope a different policy without altering other players or persistent data.
class ClockLease final {
public:
    explicit ClockLease(ClockPolicy clock):previous_(current_) {clock.Validate();current_=clock;}
    ~ClockLease() {current_=previous_;}
    ClockLease(const ClockLease&)=delete;
    ClockLease& operator=(const ClockLease&)=delete;
    static ClockPolicy Current() noexcept {return current_;}
private:
    ClockPolicy previous_;
    static inline thread_local ClockPolicy current_{};
};
}
