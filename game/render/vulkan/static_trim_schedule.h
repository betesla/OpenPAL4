#pragma once
#include "static_lease_tracker.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>

namespace pal4::vulkan {
// Unprepared entries alone can expire by age. Keep a bounded, allocation-free
// index: an overflow only costs a full walk until the next rebuild. Keys are
// looked up again, never dereferenced or held across a removal.
class StaticAgeIndex {
public:
    void Add(const void* key) noexcept {
        if(count_<keys_.size())keys_[count_]=key;
        if(count_<=keys_.size())++count_;
    }
    void Remove(const void* key) noexcept {
        if(count_>keys_.size())return;
        const auto end=keys_.begin()+count_;
        const auto it=std::find(keys_.begin(),end,key);
        if(it!=end)*it=keys_[--count_];
    }
    // A large prewarmed world can hit the page/entry limit with nothing
    // evictable. Only answer "no" from a complete, sparse index. Let the
    // original ordered search decide ties whenever eviction is possible.
    template<class Map,class Eligible>
    bool MayEvict(Map& entries,Eligible eligible)const {
        if(count_>keys_.size() || count_*3>=entries.size())return true;
        for(std::size_t i=0;i<count_;++i){
            const auto it=entries.find(keys_[i]);
            if(it==entries.end() || eligible(it->second))return true;
        }
        return false;
    }
    // visit may erase its current entry (and Remove its key), never insert.
    // A full scan also rebuilds the index from the authoritative cache.
    template<class Map,class Visit>
    void Scan(Map& entries,bool full,Visit visit){
        if(!full && count_<=keys_.size() && count_*3<entries.size()){
            // Swap removal only moves a key we have already visited.
            for(auto i=count_;i>0;--i){
                const auto it=entries.find(keys_[i-1]);
                if(it!=entries.end())visit(it);
            }
            return;
        }
        count_=0;
        for(auto it=entries.begin();it!=entries.end();){
            const auto current=it++;
            if(!current->second.prepared)Add(current->first);
            visit(current);
        }
    }
private:
    std::array<const void*,128> keys_{};
    std::size_t count_{};
};

// Pressure and page reclamation remain the responsibility of the caller on
// every frame. Expired owners can affect even prepared, recently used pages.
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
        full_=owners_.RemoveExpired() || full_ || pendingExpired_ || wrapped;
        return full_ || frame>=nextAgeScan_;
    }
    bool BeginScan() noexcept {
        const bool full=full_;
        pendingExpired_=full_=false;
        nextAgeScan_=never;
        return full;
    }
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
    bool pendingExpired_{},full_{};
};
}
