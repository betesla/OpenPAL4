#pragma once

#include "core/base/frame_profile.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <ostream>

namespace pal4::portable::profile {

// Route performance measures Ticks() -> Ticks(), not the current FrameScope.
// A hard stall often belongs to the previous render or to the *next* poll.
// Collect bounded wall-time slices across the same interval, including when
// the loop defers a present. No changes to the scheduler, scope IDs or timers.
class RouteInterval final {
    struct Part {const char* name{};double ms{};};
    std::array<Part,48> parts_{};
    std::size_t count_{};
    bool enabled_{},armed_{};
    double stamp_{},start_{},overflow_{},largest_{};
    std::array<char,64> scope_{};
    std::uint64_t frame_{},draws_{},upload_{};
    unsigned dropped_{};
public:
    explicit RouteInterval(bool enabled):enabled_(enabled){}
    void mark(const char* name) noexcept {
        if(!enabled_ || !armed_)return;
        const auto end=Now(),ms=end-stamp_;
        stamp_=end;
        if(count_<parts_.size())parts_[count_++]={name,ms};
        else overflow_+=ms;
    }
    void presented() noexcept {
        if(!enabled_)return;
        mark("present");
        if(!active)return;
        const auto& f=current;
        frame_=f.id;
        draws_=f.draws;
        upload_=f.upload_bytes;
        dropped_=f.dropped;
        // Snapshot before FrameScope resets the per-thread recorder. Events
        // may be nested; do not add them to the independent wall slices.
        for(unsigned i=0;i<f.count;++i){
            const auto& event=f.events[i];
            if(event.duration_ms>largest_){
                scope_=event.name;
                scope_.back()=0;
                largest_=event.duration_ms;
            }
        }
    }
    void boundary(std::ostream& trace,std::uint64_t elapsed,std::uint64_t interval){
        if(!enabled_)return;
        mark("events");
        const auto end=armed_?stamp_:Now();
        if(armed_ && interval>=250){
            trace<<"route stall elapsed_ms="<<elapsed<<" interval_ms="<<interval
                 <<" measured_ms="<<end-start_<<" prior_present_id="<<frame_
                 <<" draws="<<draws_<<" upload_bytes="<<upload_<<" dropped="<<dropped_;
            if(largest_>0)trace<<" prior_scope="<<scope_.data()<<':'<<largest_;
            trace<<" slices_ms=";
            for(std::size_t i=0;i<count_;++i)
                trace<<(i?",":"")<<parts_[i].name<<':'<<parts_[i].ms;
            trace<<" overflow="<<overflow_<<'\n';
        }
        armed_=true;
        start_=stamp_=end;
        count_=0;
        largest_=overflow_=0;
        dropped_=0;
        frame_=draws_=upload_=0;
    }
};

} // namespace pal4::portable::profile
