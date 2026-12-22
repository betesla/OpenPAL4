#pragma once
#include "static_lease_tracker.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>

namespace pal4::vulkan {
// Decides when the original full eligibility scan is necessary. Pressure and
// page reclamation remain the responsibility of the caller on every frame.
class StaticTrimSchedule {
public:
    void Added(const std::weak_ptr<void>& lease,bool prepared,std::uint64_t frame) {
        if(auto owner=lease.lock()) owners_.Track(owner); else pendingExpired_=true;
        if(!prepared) Schedule(frame);
    }
    bool NeedsScan(std::uint64_t frame) {
        // Unsigned frame wrap retains the original age semantics by taking the
        // conservative full path near and after wrap.
        const bool wrapped=frame<previousFrame_;
        previousFrame_=frame;
        return owners_.RemoveExpired() || pendingExpired_ || wrapped || frame>=nextAgeScan_;
    }
    void BeginScan() noexcept { pendingExpired_=false;nextAgeScan_=never; }
    void Kept(const std::weak_ptr<void>& lease,bool prepared,std::uint64_t lastFrame,
              std::uint64_t frame,std::uint32_t slots=2) noexcept {
        // The lease tracker already forgot the owner. Keep checking until
        // the final slot using its page has retired, including prepared pages.
        if(lease.expired() && frame-lastFrame<slots)pendingExpired_=true;
        if(!prepared)Schedule(lastFrame);
    }
private:
    static constexpr auto never=std::numeric_limits<std::uint64_t>::max();
    void Schedule(std::uint64_t lastFrame) noexcept {
        if(lastFrame>never-121u){nextAgeScan_=0;return;}
        nextAgeScan_=std::min(nextAgeScan_,lastFrame+121u);
    }
    StaticLeaseTracker owners_;
    std::uint64_t nextAgeScan_{never},previousFrame_{};
    bool pendingExpired_{};
};
}
