#include "core/effects/particle_visual_object.h"
#include "core/effects/particle_frame_algorithms.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <unordered_map>
#include <vector>

namespace {

void Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct Runtime : pal4::IParticleSimulationRuntime {
    std::unordered_map<std::uint32_t, std::uint32_t> words;
    std::unordered_map<std::uint32_t, std::uint8_t> bytes;
    std::vector<std::uint32_t> transforms;
    std::vector<std::uint32_t> normalized;
    std::uint32_t transform_result = 0x9000u;
    pal4::ParticleVisualPoint normalized_result{};
    pal4::ParticleVisualPoint last_direction{};
    std::uint32_t position_matrix{};

    std::uint32_t ObjectTransform(std::uint32_t frame) override {
        Check(frame == 0x1000u, "frame passed to GetObjectTransform");
        return transform_result;
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        return words.at(address);
    }
    std::uint8_t ReadByte(std::uint32_t address) override {
        return bytes.at(address);
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        words[address] = value;
    }
    void WriteByte(std::uint32_t address, std::uint8_t value) override {
        bytes[address] = value;
    }
    pal4::ParticleVisualPoint TransformVector(
        std::uint32_t matrix, pal4::ParticleVisualPoint vector) override {
        transforms.push_back(matrix);
        return {vector.x + 10.f, vector.y + 20.f, vector.z + 30.f};
    }
    pal4::ParticleVisualPoint TransformPosition(
        std::uint32_t matrix, pal4::ParticleVisualPoint point) override {
        position_matrix = matrix;
        return {point.x + 10.f, point.y + 20.f, point.z + 30.f};
    }
    pal4::ParticleVisualPoint Normalize(
        pal4::ParticleVisualPoint point) override {
        normalized.push_back(0x3044u);
        last_direction = point;
        return normalized_result;
    }
    void Float(std::uint32_t address, float value) {
        words[address] = std::bit_cast<std::uint32_t>(value);
    }
    float Float(std::uint32_t address) const {
        return std::bit_cast<float>(words.at(address));
    }
};

constexpr std::uint32_t item = 0x3000u;

void Seed(pal4::ParticleVisualState& state, Runtime& runtime) {
    state.WriteWord(44u, 0x1000u);
    state.WriteWord(160u, 0x2000u);
    state.WriteWord(164u, 0x2004u);
    state.WriteWord(208u, 1u);
    runtime.words[0x2000u] = item;
    runtime.bytes[item] = 1u;
    runtime.Float(item + 4u, 0.f);
    runtime.Float(item + 8u, 2.f);
    runtime.Float(item + 16u, 1.f);
    runtime.Float(item + 44u, 2.f);
    runtime.Float(item + 48u, 4.f);
    runtime.Float(item + 52u, 6.f);
    runtime.Float(item + 68u, 3.f);
    runtime.Float(item + 72u, 5.f);
    runtime.Float(item + 76u, 7.f);
    state.WriteWord(228u, std::bit_cast<std::uint32_t>(8.f));
    state.WriteWord(232u, std::bit_cast<std::uint32_t>(9.f));
}

void TestInactiveIndexOrder() {
    struct Indexed final : Runtime {
        std::vector<std::uint32_t> inactive;
        void NoteInactive(std::uint32_t address){ inactive.push_back(address); }
    } runtime;
    pal4::ParticleVisualState state;
    Seed(state,runtime);
    state.WriteWord(164u,0x2010u);
    state.WriteWord(208u,2u);
    runtime.words[0x2004u]=0x6000u;
    runtime.words[0x2008u]=0x5000u;
    runtime.words[0x200cu]=0x4000u;
    runtime.bytes[0x6000u]=0;
    runtime.bytes[0x5000u]=1;
    runtime.Float(0x5004u,0.5f);
    runtime.Float(0x5008u,1.f);
    runtime.bytes[0x4000u]=0;
    (void)pal4::particle_frame_detail::SimulateParticles(state,0.5,runtime);
    Check(state.ReadWord(208u)==1 &&
          runtime.inactive==std::vector<std::uint32_t>{0x6000u,0x5000u,0x4000u},
          "merge old holes and newly expired particles in slot order, not token order");
}

void TestCachedCurveRange() {
    namespace detail=pal4::particle_frame_detail;
    struct Curves final : Runtime {
        std::array<std::uint32_t,8> rgba{};
        std::array<std::uint32_t,4> size{};
        detail::ParticleCurveRange color_range,size_range;
        bool nearest_even=true;
        detail::ParticleCurveView OpenParticleCurve(std::uint32_t address,std::size_t bytes) {
            const std::span<const std::byte> data=address==0x4000u
                ? std::as_bytes(std::span<const std::uint32_t>(rgba))
                : std::as_bytes(std::span<const std::uint32_t>(size));
            Check(data.size()==bytes,"typed curve width");
            auto& range=address==0x4000u?color_range:size_range;
            return {data.data(),nearest_even && range.Bounded(data)};
        }
    } runtime;
    pal4::ParticleVisualState state;
    Seed(state,runtime);
    state.WriteByte(4u,1u);
    state.WriteByte(316u,1u);
    state.WriteByte(384u,1u);
    runtime.words[item+80u]=0x4000u;
    runtime.words[item+84u]=0x5000u;
    runtime.Float(item+8u,0x1p80f);
    runtime.rgba={1065353216u,0u,1065353216u,1053345994u,
                  3195200894u,0x80000000u,3195200894u,3183428048u};
    runtime.size={1036831949u,1036831949u,1050253722u,1050253722u};
    const auto compare=[&](float age){
        runtime.Float(item+4u,age);
        (void)detail::SimulateParticles(state,0.0,runtime);
        const auto check=[&](const auto& curve,std::uint32_t destination){
            const auto n=curve.size()/2;
            for(std::size_t i=0;i<n;++i){
                const auto expected=detail::ParticleCurveValue(
                    std::bit_cast<float>(curve[i]),std::bit_cast<float>(curve[n+i]),age,i>=2);
                Check(runtime.words.at(item+destination+static_cast<std::uint32_t>(4*i))==
                      std::bit_cast<std::uint32_t>(expected),"cached curve must preserve PC24 words");
            }
        };
        check(runtime.rgba,28u);
        check(runtime.size,20u);
    };
    for(float age : {std::bit_cast<float>(1067374870u),0.1f,0x1p-40f,0x1p40f,0x1p41f})compare(age);
    runtime.nearest_even=false;
    compare(0.1f);
    runtime.nearest_even=true;
    // A revived slot keeps its token but can now need extended PC24 exponents.
    runtime.rgba={0xff7fffffu,0u,0xff7fffffu,0u,0x7f7fffffu,0u,0x7f7fffffu,0u};
    runtime.size={0xff7fffffu,0u,0x7f7fffffu,0u};
    runtime.color_range.Invalidate();
    runtime.size_range.Invalidate();
    compare(2.f);
    Check(runtime.words[item+28u]==0x7f7fffffu && runtime.words[item+36u]==0x7f800000u,
          "revival must recheck both register and float-spill curves");
}

void TestEmptyAndInactive() {
    pal4::ParticleVisualState state;
    Runtime runtime;
    state.WriteWord(44u, 0x1000u);
    Check(pal4::ParticleVisualObject::SimulateParticles(
              state, 0.5, runtime) == 0x9000u,
          "empty array returns transform result");
    Seed(state, runtime);
    runtime.bytes[item] = 0u;
    Check(pal4::ParticleVisualObject::SimulateParticles(
              state, 0.5, runtime) == 1u &&
              runtime.Float(item + 4u) == 0.f &&
              runtime.transforms.empty(),
          "inactive item is skipped");
}

void TestAgeAndExpiry() {
    pal4::ParticleVisualState state;
    Runtime runtime;
    Seed(state, runtime);
    runtime.Float(item + 4u, 1.5f);
    Check(pal4::ParticleVisualObject::SimulateParticles(
              state, 0.5, runtime) == 1u &&
              runtime.bytes[item] == 0u &&
              state.ReadWord(208u) == 0u &&
              runtime.Float(item + 4u) == 2.f &&
              runtime.transforms.empty(),
          "item expires at equal lifetime before movement");

    Seed(state, runtime);
    runtime.Float(item + 4u, 1.4f);
    runtime.Float(item + 8u, 1.8f);
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.5, runtime);
    Check(runtime.bytes[item] == 0u && state.ReadWord(208u) == 0u,
          "item expires after lifetime");

    Seed(state, runtime);
    runtime.Float(item + 4u, 0.5f);
    runtime.Float(item + 8u, 1.f);
    (void)pal4::ParticleVisualObject::SimulateParticles(
        state, 0.50000001, runtime);
    Check(runtime.bytes[item] == 0u && runtime.Float(item + 4u) == 1.f,
          "reached rounded lifetime expires before movement");
    Seed(state,runtime);
    runtime.Float(item+4u,0.5f);runtime.Float(item+8u,1.f);
    (void)pal4::ParticleVisualObject::SimulateParticles(state,0.49999999,runtime);
    Check(runtime.bytes[item]==0u && state.ReadWord(208u)==0u && runtime.Float(item+4u)==1.f,
          "PC24 age addition reaches lifetime before the original FCOMP");
}

void TestMovementAndTransformModes() {
    for (unsigned mode = 0; mode < 3; ++mode) {
        pal4::ParticleVisualState state;
        Runtime runtime;
        Seed(state, runtime);
        state.WriteWord(240u, std::bit_cast<std::uint32_t>(2.f));
        if (mode != 0u) {
            state.WriteWord(124u, 1u);
            state.WriteByte(53u, 1u);
            state.WriteByte(54u, mode == 2u ? 1u : 0u);
        }
        Check(pal4::ParticleVisualObject::SimulateParticles(
                  state, 0.5, runtime) == 1u,
              "one simulated item");
        Check(runtime.Float(item + 4u) == 0.5f &&
                  runtime.Float(item + 48u) == 3.f,
              "age and gravity use delta");
        Check(runtime.Float(item + 68u) == (mode == 2u ? 4.f : 14.f) &&
                  runtime.Float(item + 72u) == (mode == 2u ? 7.f : 27.f) &&
                  runtime.Float(item + 76u) == (mode == 2u ? 10.f : 40.f),
              "movement uses selected matrix path");
        Check(runtime.transforms ==
                  (mode == 2u ? std::vector<std::uint32_t>{} :
                   std::vector<std::uint32_t>{mode == 0u ? 0x9000u :
                                               0x1010u}),
              "matrix selection");
        Check(runtime.Float(item + 20u) == 8.f &&
                  runtime.Float(item + 24u) == 9.f,
              "default size copied");
    }
}

void TestOptionalUpdates() {
    pal4::ParticleVisualState state;
    Runtime runtime;
    Seed(state, runtime);
    state.WriteByte(4u, 1u);
    state.WriteByte(420u, 1u);
    state.WriteByte(316u, 1u);
    state.WriteByte(384u, 1u);
    state.WriteWord(244u, std::bit_cast<std::uint32_t>(0.0001f));
    runtime.words[item + 80u] = 0x4000u;
    runtime.words[item + 84u] = 0x5000u;
    runtime.words[item + 88u] = 0x6000u;
    runtime.Float(0x6004u, 6.f);
    for (std::uint32_t i = 0u; i < 4u; ++i) {
        runtime.Float(0x4000u + i * 4u, static_cast<float>(i + 1u));
        runtime.Float(0x4010u + i * 4u, 2.f);
    }
    runtime.Float(0x5000u, 10.f);
    runtime.Float(0x5004u, 20.f);
    runtime.Float(0x5008u, 4.f);
    runtime.Float(0x500cu, 8.f);
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.5, runtime);
    Check(runtime.normalized == std::vector<std::uint32_t>{item + 68u} &&
              runtime.transforms.empty(),
          "normalization and local movement gate");
    Check(runtime.Float(item + 16u) == 4.f &&
              runtime.Float(item + 28u) == 2.f &&
              runtime.Float(item + 40u) == 5.f &&
              runtime.Float(item + 20u) == 12.f &&
              runtime.Float(item + 24u) == 24.f,
          "optional rotation, color and size curves");

    state.WriteByte(3u, 1u);
    state.WriteByte(384u, 0u);
    for (std::uint32_t i = 0u; i < 4u; ++i)
        state.WriteWord(212u + i * 4u, 0xaaa00000u + i);
    runtime.normalized.clear();
    state.WriteWord(244u, std::bit_cast<std::uint32_t>(-0.00005f));
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.5, runtime);
    Check(runtime.normalized.empty(), "subthreshold rate skips normalization");
    for (std::uint32_t i = 0u; i < 4u; ++i)
        Check(runtime.words[item + 28u + i * 4u] == 0xaaa00000u + i,
              "direct color overrides curve");
    state.WriteWord(244u, std::bit_cast<std::uint32_t>(-0.0001f));
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.5, runtime);
    Check(runtime.normalized == std::vector<std::uint32_t>{item + 68u},
          "negative rate at threshold normalizes");

    runtime.normalized.clear();
    state.WriteWord(244u, 0u);
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.5, runtime);
    Check(runtime.normalized.empty(), "zero rate skips normalization");
}

void TestH076CurrentColorPc24Golden() {
    // Direct original H_076 LZ slot1 words at the held first dialogue.
    // With the same observed age/start/slope, a wide multiply/add produces
    // RGB1060414513; native PC24 stores RGB1060414514 instead.
    pal4::ParticleVisualState state;
    Runtime runtime;
    Seed(state, runtime);
    state.WriteByte(4u, 1u);
    state.WriteByte(316u, 1u);
    runtime.words[item + 4u] = 1067374870u;
    runtime.words[item + 8u] = 1074159693u;
    runtime.words[item + 80u] = 0x4000u;
    for (std::uint32_t channel = 0u; channel < 4u; ++channel) {
        runtime.words[0x4000u + channel * 4u] =
            channel == 3u ? 1053345994u : 1065353216u;
        runtime.words[0x4010u + channel * 4u] =
            channel == 3u ? 3183428048u : 3195200894u;
    }
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.0, runtime);
    Check(runtime.words[item + 4u] == 1067374870u &&
              runtime.bytes[item] == 1u,
          "current-color golden evaluates the observed stored age without advancing it");
    for (std::uint32_t channel = 0u; channel < 4u; ++channel)
        Check(runtime.words[item + 28u + channel * 4u] ==
                  (channel == 3u ? 1049457251u : 1060414514u),
              "H076 current color matches original PC24 multiply then add words");
}

void TestSizeMultiplyAddPc24Boundary() {
    // IDA645FA6..645FC2 multiplies the slope by stored age before adding
    // the start, with PC24 rounding at both instructions. Unlike H076's
    // zero size starts, this positive nonzero start exposes the boundary.
    pal4::ParticleVisualState state;
    Runtime runtime;
    Seed(state, runtime);
    state.WriteByte(4u, 1u);
    state.WriteByte(384u, 1u);
    runtime.words[item + 4u] = 1036831949u; // float 0.1
    runtime.words[item + 84u] = 0x5000u;
    for (std::uint32_t component = 0u; component < 2u; ++component) {
        runtime.words[0x5000u + component * 4u] = 1036831949u;
        runtime.words[0x5008u + component * 4u] = 1050253722u; // float 0.3
    }
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.0, runtime);
    Check(runtime.words[item + 20u] == 1040522936u &&
              runtime.words[item + 24u] == 1040522936u,
          "positive size curve rounds multiply before add, not old double 1040522937");
}

void TestCurvePc24RegisterAndFloatSpill() {
    // Original color0/1 and both size products retain the wide PC24 exponent.
    // Color2/3 explicitly spill their products to float before adding starts.
    // A finite extended product above FLT_MAX distinguishes those paths.
    pal4::ParticleVisualState state;
    Runtime runtime;
    Seed(state, runtime);
    state.WriteByte(4u, 1u);
    state.WriteByte(316u, 1u);
    state.WriteByte(384u, 1u);
    runtime.Float(item + 4u, 2.f);
    runtime.Float(item + 8u, 3.f);
    runtime.words[item + 80u] = 0x4000u;
    runtime.words[item + 84u] = 0x5000u;
    for (std::uint32_t channel = 0u; channel < 4u; ++channel) {
        runtime.words[0x4000u + channel * 4u] = 0xff7fffffu;
        runtime.words[0x4010u + channel * 4u] = 0x7f7fffffu;
    }
    for (std::uint32_t component = 0u; component < 2u; ++component) {
        runtime.words[0x5000u + component * 4u] = 0xff7fffffu;
        runtime.words[0x5008u + component * 4u] = 0x7f7fffffu;
    }
    (void)pal4::ParticleVisualObject::SimulateParticles(state, 0.0, runtime);
    Check(runtime.words[item + 28u] == 0x7f7fffffu &&
              runtime.words[item + 32u] == 0x7f7fffffu &&
              runtime.words[item + 36u] == 0x7f800000u &&
              runtime.words[item + 40u] == 0x7f800000u,
          "color0/1 retain wide PC24 products while color2/3 spill to float");
    Check(runtime.words[item + 20u] == 0x7f7fffffu &&
              runtime.words[item + 24u] == 0x7f7fffffu,
          "both size products retain the original wide PC24 exponent");
}

void TestNormalizedPositionModes() {
    pal4::ParticleVisualState state;
    Runtime runtime;
    state.WriteWord(44u, 0x1000u);
    state.WriteByte(4u, 1u);
    state.WriteWord(244u, std::bit_cast<std::uint32_t>(2.f));
    state.WriteWord(248u, std::bit_cast<std::uint32_t>(4.f));
    state.WriteWord(252u, std::bit_cast<std::uint32_t>(5.f));
    state.WriteWord(256u, std::bit_cast<std::uint32_t>(6.f));
    runtime.Float(item + 68u, 1.f);
    runtime.Float(item + 72u, 2.f);
    runtime.Float(item + 76u, 3.f);
    runtime.normalized_result = {0.6f, 0.8f, 0.f};
    pal4::ParticleVisualObject::UpdatePositionNormalized(
        state, item + 68u, 0.5, runtime);
    Check(runtime.normalized.size() == 1u &&
              runtime.last_direction.x == 3.f &&
              runtime.last_direction.y == 3.f &&
              runtime.last_direction.z == 3.f &&
              runtime.position_matrix == 0u &&
              std::fabs(runtime.Float(item + 68u) - 1.6f) < 0.0001f &&
              std::fabs(runtime.Float(item + 72u) - 2.8f) < 0.0001f,
          "local target is normalized and scaled by rate times delta");

    state.WriteWord(124u, 1u);
    state.WriteByte(53u, 1u);
    state.WriteByte(54u, 0u);
    runtime.Float(item + 68u, 1.f);
    runtime.Float(item + 72u, 2.f);
    runtime.Float(item + 76u, 3.f);
    pal4::ParticleVisualObject::UpdatePositionNormalized(
        state, item + 68u, 0.5, runtime);
    Check(runtime.position_matrix == 0x1010u &&
              runtime.last_direction.x == 13.f &&
              runtime.last_direction.y == 23.f &&
              runtime.last_direction.z == 33.f,
          "collection child target uses frame plus 16");
    state.WriteByte(53u, 0u);
    state.WriteByte(4u, 0u);
    pal4::ParticleVisualObject::UpdatePositionNormalized(
        state, item + 68u, 0.5, runtime);
    Check(runtime.position_matrix == 0x9000u,
          "world target uses frame object transform");
    state.WriteByte(53u, 1u);
    state.WriteByte(54u, 1u);
    runtime.position_matrix = 0u;
    pal4::ParticleVisualObject::UpdatePositionNormalized(
        state, item + 68u, 0.5, runtime);
    Check(runtime.position_matrix == 0u,
          "collection local target bypasses transform");
}

}  // namespace

int main() {
    TestInactiveIndexOrder();
    TestCachedCurveRange();
    TestH076CurrentColorPc24Golden();
    TestSizeMultiplyAddPc24Boundary();
    TestCurvePc24RegisterAndFloatSpill();
    TestEmptyAndInactive();
    TestAgeAndExpiry();
    TestMovementAndTransformModes();
    TestOptionalUpdates();
    TestNormalizedPositionModes();
}
