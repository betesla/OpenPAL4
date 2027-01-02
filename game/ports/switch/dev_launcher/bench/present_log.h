#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <ostream>
#include <span>

namespace pal4::switch_game::bench {
// One producer. A returned prefix stays immutable even if the last queued
// present completes while the main thread is starting teardown.
template<std::size_t Capacity>
class PresentLog {
    std::array<std::uint64_t,Capacity> ticks_{};
    std::atomic<std::size_t> used_{};
public:
    void Append(std::uint64_t tick) noexcept {
        const auto i=used_.load(std::memory_order_relaxed);
        if(i<Capacity){
            ticks_[i]=tick;
            used_.store(i+1,std::memory_order_release);
        }
    }
    std::span<const std::uint64_t> Prefix() const noexcept {
        return {ticks_.data(),used_.load(std::memory_order_acquire)};
    }
    static constexpr std::size_t capacity=Capacity;
};

inline void WriteTicks(std::ostream& out, std::uint64_t frequency, std::uint64_t firstScene,
                       std::span<const std::uint64_t> ticks) {
    out << frequency << ' ' << firstScene << '\n';
    for(auto tick:ticks)out << tick << '\n';
}
}
