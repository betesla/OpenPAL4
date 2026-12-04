#pragma once
#include "core/session/input_manager.h"
#include <cstdint>

namespace pal4::portable {
struct DirectionButtons { bool forward{},backward{},left{},right{}; };
struct DirectionKeySnapshot {std::uint32_t state{},mode{},count{};};
struct DirectionInputSnapshot {std::uint32_t milliseconds{};DirectionKeySnapshot forward,backward,left,right;};

// Owns original keyboard and semantic timing records across game frames.
class DirectionInput {
public:
    DirectionInput();
    void Reset();
    void Sample(float x,float y,std::uint32_t milliseconds);
    void SampleFrame(float x,float y,float elapsed);
    DirectionButtons Buttons() const;
    DirectionInputSnapshot Snapshot() const;
private:
    pal4::InputManager manager_;
    double elapsed_milliseconds_{1};
    std::uint32_t sampled_milliseconds_{};
};
}
