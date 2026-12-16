#pragma once
#include <cstddef>
#include <unordered_set>
#include <vector>

namespace pal4::portable {
class EffectNested;

// The original object queue is ordered independently of the document tree.
// Normally use deterministic parent-first traversal. For a recorded queue,
// a node whose turn preceded its parent cannot run again on the same tick.
// This scope never changes object ownership, timestamps or RNG values.
class ScopedEffectQueueOrder final {
public:
    struct Earlier {
        std::unordered_set<const EffectNested*> nested;
        std::vector<std::vector<std::size_t>> order;
    };
    explicit ScopedEffectQueueOrder(const Earlier& earlier) noexcept
        : previous_(current_) { current_ = earlier.nested.empty() && earlier.order.empty() ? nullptr : &earlier; }
    ScopedEffectQueueOrder(Earlier&&) = delete;
    ~ScopedEffectQueueOrder() { current_ = previous_; }
    ScopedEffectQueueOrder(const ScopedEffectQueueOrder&) = delete;
    ScopedEffectQueueOrder& operator=(const ScopedEffectQueueOrder&) = delete;
    static const Earlier* RecordedOrder() noexcept {
        return current_ && !current_->order.empty() ? current_ : nullptr;
    }
    static bool AlreadyVisited(const EffectNested* node) noexcept {
        return current_ && current_->order.empty() && current_->nested.contains(node);
    }
private:
    inline static thread_local const Earlier* current_{};
    const Earlier* previous_;
};
} // namespace pal4::portable
