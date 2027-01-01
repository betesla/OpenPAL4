#pragma once
#include <cstdint>

namespace pal4::presentation {
// A presentation-only repeat is not a simulation tick of length zero.
// Only the already updated pose of the current binding may be reused.
class RenderHold final {
    inline static thread_local bool active_{};
    bool saved_;
public:
    explicit RenderHold(bool held) noexcept : saved_(active_) { active_=held; }
    ~RenderHold(){ active_=saved_; }
    RenderHold(const RenderHold&)=delete;
    RenderHold& operator=(const RenderHold&)=delete;
    static bool CanReuse(std::uint64_t generation,std::uint64_t updated,
                         std::uint64_t activatedAt,std::uint64_t updatedAt) noexcept {
        return active_ && generation && updated==generation && updatedAt>activatedAt;
    }
};
}
