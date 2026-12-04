#pragma once
#include "core/effects/particle_visual_object.h"
#include <cstdint>
#include <stdexcept>
namespace pal4::portable {
// Exclusive to portable simulation: callbacks do not mutate state during a frame.
class ParticleSimulationStateView {
    template<std::size_t> static constexpr bool supported_fallback = false;
    ParticleVisualState& owner_;
    std::uint32_t w44_;
    std::uint32_t w124_;
    std::uint32_t w160_;
    std::uint32_t w164_;
    std::uint32_t w208_;
    std::uint32_t w212_;
    std::uint32_t w216_;
    std::uint32_t w220_;
    std::uint32_t w224_;
    std::uint32_t w228_;
    std::uint32_t w232_;
    std::uint32_t w240_;
    std::uint32_t w244_;
    std::uint32_t w248_;
    std::uint32_t w252_;
    std::uint32_t w256_;
    std::uint8_t b3_;
    std::uint8_t b4_;
    std::uint8_t b53_;
    std::uint8_t b54_;
    std::uint8_t b316_;
    std::uint8_t b384_;
    std::uint8_t b420_;
public:
    explicit ParticleSimulationStateView(ParticleVisualState& state):owner_(state),w44_(state.ReadWord(44u)),w124_(state.ReadWord(124u)),w160_(state.ReadWord(160u)),w164_(state.ReadWord(164u)),w208_(state.ReadWord(208u)),w212_(state.ReadWord(212u)),w216_(state.ReadWord(216u)),w220_(state.ReadWord(220u)),w224_(state.ReadWord(224u)),w228_(state.ReadWord(228u)),w232_(state.ReadWord(232u)),w240_(state.ReadWord(240u)),w244_(state.ReadWord(244u)),w248_(state.ReadWord(248u)),w252_(state.ReadWord(252u)),w256_(state.ReadWord(256u)),b3_(state.ReadByte(3u)),b4_(state.ReadByte(4u)),b53_(state.ReadByte(53u)),b54_(state.ReadByte(54u)),b316_(state.ReadByte(316u)),b384_(state.ReadByte(384u)),b420_(state.ReadByte(420u)){}
    template<std::size_t Offset> std::uint32_t Word() const {
        if constexpr (Offset==44u) return w44_;
        else if constexpr (Offset==124u) return w124_;
        else if constexpr (Offset==160u) return w160_;
        else if constexpr (Offset==164u) return w164_;
        else if constexpr (Offset==208u) return w208_;
        else if constexpr (Offset==212u) return w212_;
        else if constexpr (Offset==216u) return w216_;
        else if constexpr (Offset==220u) return w220_;
        else if constexpr (Offset==224u) return w224_;
        else if constexpr (Offset==228u) return w228_;
        else if constexpr (Offset==232u) return w232_;
        else if constexpr (Offset==240u) return w240_;
        else if constexpr (Offset==244u) return w244_;
        else if constexpr (Offset==248u) return w248_;
        else if constexpr (Offset==252u) return w252_;
        else if constexpr (Offset==256u) return w256_;
        else {static_assert(supported_fallback<Offset>,"unsupported simulation word");return 0;}
    }
    template<std::size_t Offset> std::uint8_t Byte() const {
        if constexpr (Offset==3u) return b3_;
        else if constexpr (Offset==4u) return b4_;
        else if constexpr (Offset==53u) return b53_;
        else if constexpr (Offset==54u) return b54_;
        else if constexpr (Offset==316u) return b316_;
        else if constexpr (Offset==384u) return b384_;
        else if constexpr (Offset==420u) return b420_;
        else {static_assert(supported_fallback<Offset>,"unsupported simulation byte");return 0;}
    }
    void WriteWord(std::size_t offset,std::uint32_t value){
        if(offset!=208u)throw std::logic_error("unexpected particle simulation state write");
        owner_.WriteWord(offset,value);w208_=value;
    }
};
}
