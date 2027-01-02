#pragma once
#include "core/effects/particle_visual_object.h"
#include "core/math/pc24_arithmetic.h"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

namespace pal4::particle_frame_detail {
// One algorithm body for the original virtual boundary and typed port adapter.
// IDA 645DC0 (simulation), 647EE0 (normalization), 6464F0 (PTank).
// Only dispatch is specialized: preserve operation order and scalar narrowing.
inline std::int32_t TruncateInt(double number) {
    if (!std::isfinite(number) || number < -2147483648.0 ||
        number >= 2147483648.0)
        return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(number);
}

inline std::uint8_t ColorByte(float value) {
    const auto scaled = static_cast<float>(
        static_cast<double>(value) * 255.0 + 0.5);
    return static_cast<std::uint8_t>(TruncateInt(scaled));
}

inline float ParticleCurveValue(float start, float slope,
                                float stored_age,
                                bool store_product_as_float) noexcept {
    auto product = detail::Pc24(slope) * detail::Pc24(stored_age);
    if (store_product_as_float)
        product = detail::Pc24(static_cast<float>(product));
    return static_cast<float>(detail::Pc24(start) + product);
}

inline bool ParticleCurveBinary32Input(float value) noexcept {
    const auto magnitude=std::bit_cast<std::uint32_t>(value)&0x7fffffffu;
    constexpr auto minimum=std::bit_cast<std::uint32_t>(0x1p-40f);
    constexpr auto maximum=std::bit_cast<std::uint32_t>(0x1p40f);
    return magnitude==0u || magnitude-minimum<=maximum-minimum;
}

// Requires round-to-nearest-even and fp contraction disabled. Binary32 and
// PC24 share a 24-bit significand. With these bounds, the rounded product
// is normal or zero, and a nonzero sum (including cancellation) stays normal.
inline float ParticleCurveValueBinary32(float start, float slope, float age,
                                       bool store_product_as_float) noexcept {
    if (!ParticleCurveBinary32Input(start) || !ParticleCurveBinary32Input(slope) ||
        !ParticleCurveBinary32Input(age))
        return ParticleCurveValue(start,slope,age,store_product_as_float);
    const float product=slope*age;
    return start+product;
}

// Start/slope pairs only change at emission. The port owns one of these
// per token page, invalidated on writes. Never cache age or the FP mode.
class ParticleCurveRange {
    enum class Range : std::uint8_t { unknown, bounded, other };
    Range range_{};
public:
    void Invalidate() noexcept { range_=Range::unknown; }
    bool Bounded(std::span<const std::byte> data) noexcept {
        if(range_==Range::unknown){
            range_=Range::bounded;
            for(std::size_t i=0;i+sizeof(float)<=data.size();i+=sizeof(float)){
                float value;
                std::memcpy(&value,data.data()+i,sizeof(value));
                if(!ParticleCurveBinary32Input(value)){range_=Range::other;break;}
            }
        }
        return range_==Range::bounded;
    }
};

struct ParticleCurveView {
    const std::byte* data;
    bool binary32;
    float operator()(std::uint32_t offset) const {
        float value;
        std::memcpy(&value,data+offset,sizeof(value));
        return value;
    }
};

template<class Runtime>
float EvaluateParticleCurve(Runtime& runtime,float start,float slope,float age,
                            bool store_product_as_float) {
    if constexpr (requires { runtime.EvaluateParticleCurve(start,slope,age,store_product_as_float); })
        return runtime.EvaluateParticleCurve(start,slope,age,store_product_as_float);
    else
        return ParticleCurveValue(start,slope,age,store_product_as_float);
}

template<class State>
inline float StateFloat(const State& state, std::size_t offset) {
    return std::bit_cast<float>(state.ReadWord(offset));
}

template <typename Runtime>
float ExternalFloat(Runtime& runtime, std::uint32_t address) {
    return std::bit_cast<float>(runtime.ReadWord(address));
}

template<std::size_t Bytes, class Runtime>
auto OpenParticleCurve(Runtime& runtime, std::uint32_t address) {
    if constexpr (requires { runtime.OpenParticleCurve(address, Bytes); })
        return runtime.OpenParticleCurve(address, Bytes);
    else
        return [&runtime, address](std::uint32_t offset) {
            return ExternalFloat(runtime, address + offset);
        };
}

template<std::uint32_t Components, std::uint32_t Destination, class Runtime, class Record>
void ApplyParticleCurve(Runtime& runtime, Record& record, std::uint32_t address) {
    constexpr auto width=Components*4u;
    const auto curve=OpenParticleCurve<2u*width>(runtime,address);
    const auto age=record.ReadFloat(4u);
    if constexpr (requires { curve.binary32; }) {
        if(curve.binary32 && ParticleCurveBinary32Input(age)){
            // Same rounding boundaries as ParticleCurveValueBinary32. Keep
            // the entire vector on one branch so the compiler can use SIMD.
            for(std::uint32_t i=0;i<width;i+=4u){
                const float product=curve(width+i)*age;
                record.WriteFloat(Destination+i,curve(i)+product);
            }
            return;
        }
    }
    for(std::uint32_t i=0;i<width;i+=4u)
        record.WriteFloat(Destination+i,
            EvaluateParticleCurve(runtime,curve(i),curve(width+i),age,i>=8u));
}

template <typename Runtime>
void WriteExternalFloat(Runtime& runtime,
                        std::uint32_t address, float value) {
    runtime.WriteWord(address, std::bit_cast<std::uint32_t>(value));
}

template<class Runtime>
struct RuntimeParticleRecord {
    Runtime& runtime;
    std::uint32_t address;
    std::uint32_t ReadWord(std::uint32_t offset) {
        return runtime.ReadWord(address + offset);
    }
    void WriteWord(std::uint32_t offset, std::uint32_t value) {
        runtime.WriteWord(address + offset, value);
    }
    std::uint8_t ReadByte(std::uint32_t offset) {
        return runtime.ReadByte(address + offset);
    }
    void WriteByte(std::uint32_t offset, std::uint8_t value) {
        runtime.WriteByte(address + offset, value);
    }
    float ReadFloat(std::uint32_t offset) {
        return std::bit_cast<float>(ReadWord(offset));
    }
    void WriteFloat(std::uint32_t offset, float value) {
        WriteWord(offset, std::bit_cast<std::uint32_t>(value));
    }
};

template<class Runtime>
auto OpenParticleRecord(Runtime& runtime, std::uint32_t address) {
    if constexpr (requires { runtime.OpenParticleRecord(address); })
        return runtime.OpenParticleRecord(address);
    else
        return RuntimeParticleRecord<Runtime>{runtime, address};
}

template<class Runtime, class Stream>
void WriteStreamWord(Runtime& runtime, Stream& stream,
                     std::uint32_t offset, std::uint32_t value) {
    if constexpr (requires { stream.WriteWord(offset, value); })
        stream.WriteWord(offset, value);
    else
        runtime.WriteWord(stream.address + offset, value);
}

template<class Runtime, class Stream>
void WriteStreamByte(Runtime& runtime, Stream& stream,
                     std::uint32_t offset, std::uint8_t value) {
    if constexpr (requires { stream.WriteByte(offset, value); })
        stream.WriteByte(offset, value);
    else
        runtime.WriteByte(stream.address + offset, value);
}

template<class Stream>
void AdvanceStream(Stream& stream) {
    if constexpr (requires { stream.Advance(); })
        stream.Advance();
    else
        stream.address += stream.stride;
}

template<std::size_t Offset, class State>
std::uint32_t SimulationWord(const State& state) {
    if constexpr (requires { state.template Word<Offset>(); }) return state.template Word<Offset>();
    else return state.ReadWord(Offset);
}
template<std::size_t Offset, class State>
std::uint8_t SimulationByte(const State& state) {
    if constexpr (requires { state.template Byte<Offset>(); }) return state.template Byte<Offset>();
    else return state.ReadByte(Offset);
}

template<class State, class Record, class Runtime>
void UpdatePositionNormalized(
    State& state, Record& record,
    double delta, Runtime& runtime) {
    const ParticleVisualPoint local{std::bit_cast<float>(SimulationWord<248u>(state)),
                                    std::bit_cast<float>(SimulationWord<252u>(state)),
                                    std::bit_cast<float>(SimulationWord<256u>(state))};
    ParticleVisualPoint target = local;
    if (SimulationWord<124u>(state) == 1u && SimulationByte<53u>(state) != 0u) {
        if (SimulationByte<54u>(state) == 0u)
            target = runtime.TransformPosition(SimulationWord<44u>(state) + 16u,
                                               local);
    } else if (SimulationByte<4u>(state) == 0u) {
        target = runtime.TransformPosition(
            runtime.ObjectTransform(SimulationWord<44u>(state)), local);
    }
    const ParticleVisualPoint current{record.ReadFloat(68u),
                                      record.ReadFloat(72u),
                                      record.ReadFloat(76u)};
    const auto direction = runtime.Normalize({target.x - current.x,
                                              target.y - current.y,
                                              target.z - current.z});
    const auto distance = static_cast<double>(std::bit_cast<float>(SimulationWord<244u>(state))) * delta;
    record.WriteFloat(68u,
        static_cast<float>(static_cast<double>(current.x) +
                           static_cast<double>(direction.x) * distance));
    record.WriteFloat(72u,
        static_cast<float>(static_cast<double>(current.y) +
                           static_cast<double>(direction.y) * distance));
    record.WriteFloat(76u,
        static_cast<float>(static_cast<double>(current.z) +
                           static_cast<double>(direction.z) * distance));
}

template<class State, class Runtime>
void UpdatePositionNormalized(
    State& state, std::uint32_t position,
    double delta, Runtime& runtime) {
    const ParticleVisualPoint local{std::bit_cast<float>(SimulationWord<248u>(state)),
                                    std::bit_cast<float>(SimulationWord<252u>(state)),
                                    std::bit_cast<float>(SimulationWord<256u>(state))};
    ParticleVisualPoint target = local;
    if (SimulationWord<124u>(state) == 1u && SimulationByte<53u>(state) != 0u) {
        if (SimulationByte<54u>(state) == 0u)
            target = runtime.TransformPosition(SimulationWord<44u>(state) + 16u,
                                               local);
    } else if (SimulationByte<4u>(state) == 0u) {
        target = runtime.TransformPosition(
            runtime.ObjectTransform(SimulationWord<44u>(state)), local);
    }
    const ParticleVisualPoint current{
        ExternalFloat(runtime, position),
        ExternalFloat(runtime, position + 4u),
        ExternalFloat(runtime, position + 8u)};
    const auto direction = runtime.Normalize({target.x - current.x,
                                              target.y - current.y,
                                              target.z - current.z});
    const auto distance = static_cast<double>(std::bit_cast<float>(SimulationWord<244u>(state))) * delta;
    WriteExternalFloat(runtime, position,
        static_cast<float>(static_cast<double>(current.x) +
                           static_cast<double>(direction.x) * distance));
    WriteExternalFloat(runtime, position + 4u,
        static_cast<float>(static_cast<double>(current.y) +
                           static_cast<double>(direction.y) * distance));
    WriteExternalFloat(runtime, position + 8u,
        static_cast<float>(static_cast<double>(current.z) +
                           static_cast<double>(direction.z) * distance));
}

// PTank pre-roll can replay a contiguous run of live steps for one
// record. Every motion term is narrowed on every step, as in a normal frame.
// Size and color curves overwrite their destinations from the final age.
template<class State, class Record, class Runtime>
void IntegrateLiveParticle(State& state, Record& record, double delta,
                           Runtime& runtime, std::uint32_t frame,
                           std::uint32_t object_matrix, unsigned steps) {
    for (unsigned step=0;step<steps;++step) {
        ParticleVisualPoint movement{
            static_cast<float>(static_cast<double>(record.ReadFloat(44u)) * delta),
            static_cast<float>(static_cast<double>(record.ReadFloat(48u)) * delta),
            static_cast<float>(static_cast<double>(record.ReadFloat(52u)) * delta)};
        if (SimulationWord<124u>(state) == 1u && SimulationByte<53u>(state) != 0u) {
            if (SimulationByte<54u>(state) == 0u)
                movement = runtime.TransformVector(frame + 16u, movement);
        } else if (SimulationByte<4u>(state) == 0u) {
            movement = runtime.TransformVector(object_matrix, movement);
        }
        for (std::uint32_t axis = 0u; axis < 3u; ++axis) {
            const auto offset = 68u + axis * 4u;
            const auto component = axis == 0u ? movement.x
                                 : axis == 1u ? movement.y : movement.z;
            record.WriteFloat(offset, static_cast<float>(
                static_cast<double>(record.ReadFloat(offset)) + component));
        }
        record.WriteFloat(48u, static_cast<float>(
            static_cast<double>(record.ReadFloat(48u)) -
            static_cast<double>(std::bit_cast<float>(SimulationWord<240u>(state))) * delta));

        const float normalized_rate =
            std::bit_cast<float>(SimulationWord<244u>(state));
        constexpr float epsilon = 0.000099999997f;
        if (std::isnan(normalized_rate) || normalized_rate <= -epsilon ||
            normalized_rate >= epsilon)
            UpdatePositionNormalized(state, record, delta, runtime);

        if (SimulationByte<420u>(state) != 0u) {
            const auto data = record.ReadWord(88u);
            record.WriteFloat(16u, static_cast<float>(
                static_cast<double>(ExternalFloat(runtime, data + 4u)) * delta +
                record.ReadFloat(16u)));
        }
    }
    if (SimulationByte<3u>(state) != 0u) {
        record.WriteWord(28u, SimulationWord<212u>(state));
        record.WriteWord(32u, SimulationWord<216u>(state));
        record.WriteWord(36u, SimulationWord<220u>(state));
        record.WriteWord(40u, SimulationWord<224u>(state));
    } else if (SimulationByte<316u>(state) != 0u) {
        ApplyParticleCurve<4u,28u>(runtime,record,record.ReadWord(80u));
    }
    if (SimulationByte<384u>(state) != 0u) {
        ApplyParticleCurve<2u,20u>(runtime,record,record.ReadWord(84u));
    } else {
        record.WriteWord(20u, SimulationWord<228u>(state));
        record.WriteWord(24u, SimulationWord<232u>(state));
    }
}

template<class State, class Runtime>
std::uint32_t SimulateParticles(
    State& state, double delta,
    Runtime& runtime) {
    const auto frame = SimulationWord<44u>(state);
    const auto object_matrix = runtime.ObjectTransform(frame);
    const auto begin = SimulationWord<160u>(state);
    if (begin == 0u) return object_matrix;

    std::uint32_t index = 0u;
    for (;;) {
        const auto current = SimulationWord<160u>(state);
        if (current == 0u) return object_matrix;
        const auto count = (SimulationWord<164u>(state) - current) / 4u;
        if (index >= count) return count;
        const auto item = runtime.ReadWord(current + index * 4u);
        ++index;
        auto record = OpenParticleRecord(runtime, item);
        if (record.ReadByte(0u) == 0u) {
            if constexpr (requires { runtime.NoteInactive(item); }) runtime.NoteInactive(item);
            continue;
        }

        const float previous = record.ReadFloat(4u);
        const float age = static_cast<float>(static_cast<double>(previous) + delta);
        record.WriteFloat(4u, age);
        if (age >= static_cast<double>(record.ReadFloat(8u))) {
            if constexpr (requires { runtime.Retire(index, record, previous, state); })
                runtime.Retire(index-1,record,previous,state);
            record.WriteByte(0u, 0u);
            state.WriteWord(208u, SimulationWord<208u>(state) - 1u);
            if constexpr (requires { runtime.NoteInactive(item); }) runtime.NoteInactive(item);
            continue;
        }

        if constexpr (requires { runtime.Defer(index); }) runtime.Defer(index-1);
        else IntegrateLiveParticle(state,record,delta,runtime,frame,object_matrix,1u);
    }
}

template<class Runtime, class Record, class P, class C, class S, class U, class R>
void PackLiveParticle(ParticleVisualState& state, Runtime& runtime, Record& record,
                      P& position, C& color, S& size, U& uv, R& rotation) {
    const auto fade = static_cast<float>(
        1.0 - static_cast<double>(record.ReadFloat(4u)) /
                  static_cast<double>(record.ReadFloat(8u)));
    ParticleVisualPoint point{
        record.ReadFloat(68u), record.ReadFloat(72u),
        record.ReadFloat(76u)};
    if (state.ReadByte(4u) != 0u)
        point = runtime.TransformPosition(
            runtime.ObjectTransform(state.ReadWord(44u)), point);
    WriteStreamWord(runtime, position, 0u, std::bit_cast<std::uint32_t>(point.x));
    WriteStreamWord(runtime, position, 4u, std::bit_cast<std::uint32_t>(point.y));
    WriteStreamWord(runtime, position, 8u, std::bit_cast<std::uint32_t>(point.z));

    WriteStreamByte(runtime, color, 0u, ColorByte(record.ReadFloat(28u)));
    WriteStreamByte(runtime, color, 1u, ColorByte(record.ReadFloat(32u)));
    WriteStreamByte(runtime, color, 2u, ColorByte(record.ReadFloat(36u)));
    const auto alpha = ColorByte(record.ReadFloat(40u));
    const auto multiplier = state.ReadByte(2u) != 0u ? fade : 1.f;
    WriteStreamByte(runtime, color, 3u,
        static_cast<std::uint8_t>(TruncateInt(
            static_cast<float>(alpha * multiplier))));

    WriteStreamWord(runtime, size, 0u, record.ReadWord(20u));
    WriteStreamWord(runtime, size, 4u, record.ReadWord(24u));
    WriteStreamWord(runtime, uv, 0u, 0u);
    WriteStreamWord(runtime, uv, 4u, 0u);
    WriteStreamWord(runtime, uv, 8u, 0x3f800000u);
    WriteStreamWord(runtime, uv, 12u, 0x3f800000u);
    WriteStreamWord(runtime, rotation, 0u, record.ReadWord(16u));
}

template<class Runtime>
int RenderTank(
    ParticleVisualState& state, Runtime& runtime) {
    const auto atomic = state.ReadWord(40u);
    constexpr std::uint32_t write_access = 0x40000000u;
    auto position = runtime.Lock(atomic, 1u, write_access);
    auto color = runtime.Lock(atomic, 2u, write_access);
    auto size = runtime.Lock(atomic, 4u, write_access);
    auto uv = runtime.Lock(atomic, 128u, write_access);
    auto rotation = runtime.Lock(atomic, 32u, write_access);

    for (std::int32_t index = 0;
         index < static_cast<std::int32_t>(state.ReadWord(204u)); ++index) {
        const auto item = runtime.ReadWord(
            state.ReadWord(160u) + static_cast<std::uint32_t>(index) * 4u);
        auto record = OpenParticleRecord(runtime, item);
        if (record.ReadByte(0u) == 0u) {
            for (std::uint32_t channel = 0u; channel < 4u; ++channel)
                WriteStreamByte(runtime, color, channel, 0u);
        } else {
            PackLiveParticle(state,runtime,record,position,color,size,uv,rotation);
        }
        AdvanceStream(position);
        AdvanceStream(color);
        AdvanceStream(size);
        AdvanceStream(uv);
        AdvanceStream(rotation);
    }
    return runtime.Unlock(atomic);
}

} // namespace pal4::particle_frame_detail
