#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace pal4::portable::rw_collision {
using Vector3 = std::array<float,3>;
struct Sector {
    std::uint8_t type{},contents{};
    std::uint16_t index{};
    float value{};
};
struct Split {Sector left{},right{};};
struct Tree {
    Vector3 minimum{},maximum{};
    std::uint16_t entry_count{};
    std::vector<Split> splits;
    // Empty means entries are already in geometry order.
    std::vector<std::uint16_t> entry_map;
    std::uint32_t stream_flags{};
};
struct EntryRange {std::uint16_t start{},count{};};
// Call once after loading and before publishing a tree. The validated value
// must not be modified while any iterator uses it.
void ValidateTree(const Tree& tree);

// The referenced tree must remain alive and unchanged for the iterator's life.
class LineIterator final {
public:
    LineIterator(const Tree& tree,const Vector3& start,const Vector3& end,
                 std::optional<Vector3> padding=std::nullopt);
    // World LINE traversal already clipped this original line to a BSP leaf.
    LineIterator(const Tree& tree,const Vector3& start,const Vector3& end,
                 const Vector3& padding,float begin,float end_parameter);
    std::optional<EntryRange> NextEntries();
    void SetFarClip(float fraction);
private:
    struct Node {Sector sector;float begin{},end{};};
    const Tree& tree_;
    Vector3 start_{},delta_{},reciprocal_{},padding_{};
    std::vector<Node> stack_;
};
}
