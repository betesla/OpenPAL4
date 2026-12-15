#pragma once

#include <cstdint>
#include <cstddef>
#include <string_view>

namespace pal4 {

// Typed 575F40 frame services. The state can be owned directly by portable
// callers, or read from the original-shaped image by the native adapter.
struct CombatSystemFrameState {
    std::uint8_t alternate{};
    std::uint8_t force_normal{};
    std::uint8_t preserve_normal{};
    std::uint8_t reserved503{};
    std::uint32_t result{};
    std::uint32_t phase{};
    float elapsed{};
    std::uint8_t inactive{};
    std::uint8_t cold_initialized{};
    std::uint8_t reserved518{};
    std::uint8_t property519{};

    constexpr CombatSystemFrameState() = default;
    constexpr CombatSystemFrameState(bool alternate_value, std::uint32_t result_value,
        std::uint32_t phase_value, float elapsed_value, std::uint8_t inactive_value)
        : alternate(alternate_value), result(result_value), phase(phase_value),
          elapsed(elapsed_value), inactive(inactive_value) {}
};
static_assert(sizeof(CombatSystemFrameState) == 20u);
static_assert(offsetof(CombatSystemFrameState, result) == 4u);
static_assert(offsetof(CombatSystemFrameState, phase) == 8u);
static_assert(offsetof(CombatSystemFrameState, elapsed) == 12u);
static_assert(offsetof(CombatSystemFrameState, inactive) == 16u);

class ICombatSystemFrameUpdateServices {
public:
    virtual ~ICombatSystemFrameUpdateServices() = default;
    virtual float FrameScale() const { return 1.f; }
    virtual std::uint32_t RandomNumber() = 0;
    // The original stage iterator ignores bucket; it does not randomly choose
    // an actor. Virtual16 is the stage vector count, virtual12 its current actor.
    virtual std::uint32_t CreateQuickEndIterator(std::uint32_t bucket) = 0;
    virtual std::int32_t GetCandidateCount(std::uint32_t iterator) = 0;
    virtual std::uint32_t GetCandidateActor(std::uint32_t iterator) = 0;
    virtual void RunCandidateAction(std::uint32_t actor) = 0;
    virtual void ReleaseCandidate(std::uint32_t iterator,std::uint32_t flag) = 0;
    virtual void DispatchScriptEvent(std::string_view,std::uint32_t payload) = 0;
    virtual void UpdateTimedEffects(float delta) = 0;
    virtual void UpdateActorData(float delta) = 0;
    virtual void DispatchSystemUpdate(float delta) = 0;
    virtual void UpdateConsoleAnimation(float delta) = 0;
    virtual void UpdateWorldAndInput(float delta) = 0;
    virtual void UpdateGameObject(float delta) = 0;
    virtual void CloseCombatUi(std::uint32_t object) = 0;
    virtual void EndCombat(std::uint32_t object) = 0;
};

class ICombatSystemUpdateServices : public ICombatSystemFrameUpdateServices {
public:
    virtual std::uint32_t ReadWord(std::uint32_t address) = 0;
    virtual void WriteWord(std::uint32_t address, std::uint32_t value) = 0;
    virtual std::uint8_t ReadByte(std::uint32_t address) = 0;
};

class ICombatSystemUpdateRuntime {
public:
    virtual ~ICombatSystemUpdateRuntime() = default;
    [[nodiscard]] virtual std::uint32_t ReadWord(std::uint32_t address) = 0;
    virtual void WriteWord(std::uint32_t address, std::uint32_t value) = 0;
    [[nodiscard]] virtual std::uint8_t ReadByte(std::uint32_t address) = 0;
    [[nodiscard]] virtual std::uint32_t RandomNumber() = 0;
    [[nodiscard]] virtual std::uint32_t GetActorManager() = 0;
    [[nodiscard]] virtual std::uint32_t SelectQuickEndCandidate(
        std::uint32_t collection, std::uint32_t bucket) = 0;
    [[nodiscard]] virtual std::int32_t GetCandidateCount(
        std::uint32_t candidate) = 0;
    [[nodiscard]] virtual std::uint32_t GetCandidateActor(
        std::uint32_t candidate) = 0;
    virtual void RunCandidateAction(std::uint32_t actor) = 0;
    virtual void ReleaseCandidate(std::uint32_t candidate,
                                  std::uint32_t deleting_flag) = 0;
    [[nodiscard]] virtual std::uint32_t DispatchScriptEvent(
        std::string_view name, std::uint32_t payload) = 0;
    virtual void UpdateTimedEffects(float delta) = 0;
    virtual void UpdateActorData(std::uint32_t manager,
                                 std::uint32_t delta_bits) = 0;
    virtual void DispatchSystemUpdate(std::uint32_t system_manager,
                                      std::uint32_t delta_bits) = 0;
    [[nodiscard]] virtual std::uint32_t UpdateConsoleAnimation(
        float delta) = 0;
    virtual void UpdateWorldAndInput(float delta) = 0;
    [[nodiscard]] virtual std::uint32_t UpdateGameObject(
        float delta) = 0;
    virtual void CloseCombatUi(std::uint32_t object) = 0;
    virtual void EndCombat(std::uint32_t object) = 0;
};

class CombatSystemUpdate final {
public:
    static bool RequiresQuickResolution(std::uint8_t inactive,float seconds) noexcept;
    static void Advance(std::uint32_t object,float delta,
        std::uint32_t quick_end_payload_seed,ICombatSystemUpdateServices&);
    static void Advance(std::uint32_t owner, float delta,
        std::uint32_t quick_end_payload_seed, CombatSystemFrameState&,
        ICombatSystemFrameUpdateServices&);
    // IDA 0x575f40.
    [[nodiscard]] static std::uint32_t Update(
        std::uint32_t object, float delta,
        std::uint32_t quick_end_payload_seed,
        ICombatSystemUpdateRuntime& runtime);
};

}  // namespace pal4
