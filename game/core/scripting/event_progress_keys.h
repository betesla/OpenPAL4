#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace pal4 {
// DialogManager event tree116: unsigned ordering and duplicate suppression.
// Uses the host STL; no original private tree layout or allocator is emulated.
inline void InsertEventProgressKey(std::vector<std::uint32_t>& keys, std::uint32_t key) {
    const auto at = std::lower_bound(keys.begin(), keys.end(), key);
    if (at == keys.end() || *at != key) keys.insert(at, key);
}
inline bool ContainsEventProgressKey(std::span<const std::uint32_t> keys, std::uint32_t key) {
    return std::binary_search(keys.begin(), keys.end(), key);
}
} // namespace pal4
