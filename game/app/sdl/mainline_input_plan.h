#pragma once
#include <cstdint>
#include <istream>
#include <optional>
#include <vector>
namespace pal4::graphics::test {
struct MainlineInput {float x{},y{};bool confirm{};};
// Diagnostic controls only: duration,x,y,confirm per line. No commands that
// write game state, select objects or call scripts are accepted.
class MainlineInputPlan {
    struct Segment {std::uint32_t end;MainlineInput input;};
    std::vector<Segment> segments_;
public:
    explicit MainlineInputPlan(std::istream&);
    std::uint32_t Frames()const;
    std::optional<MainlineInput> At(std::uint32_t frame)const;
};
}
