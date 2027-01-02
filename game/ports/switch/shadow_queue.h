#pragma once
#include <array>
#include <cstddef>

namespace pal4::switch_game {
// Configured on the game thread before device creation. Each host snapshots
// the setting: changing the size of a live raster's slot array is not safe.
inline thread_local bool queueShadows{};
inline void ConfigureShadowQueue(bool enabled) noexcept { queueShadows=enabled; }

// Only the recording thread accesses this FIFO. An entry borrows a finished
// command buffer and a fence (unsignaled for fresh transfers, possibly still
// signaled for a previous mask). Flush before recycling either object.
template<class Command,class Fence,std::size_t Capacity=16>
class ShadowQueue {
    struct Entry { Command command; Fence fence; };
    std::array<Entry,Capacity> entries_{};
    std::size_t count_{};
public:
    bool Empty() const noexcept {return count_==0;}
    bool Full() const noexcept {return count_==Capacity;}
    bool Contains(Fence fence) const noexcept {
        for(std::size_t i=0;i<count_;++i)if(entries_[i].fence==fence)return true;
        return false;
    }
    void Push(Command command,Fence fence) noexcept {
        entries_[count_++]={command,fence};
    }
    template<class Submit>
    void Drain(Submit submit) {
        const auto count=count_;
        count_=0; // A failed submission is terminal. Never replay the prefix.
        for(std::size_t i=0;i<count;++i)submit(entries_[i].command,entries_[i].fence);
    }
};
} // namespace pal4::switch_game
