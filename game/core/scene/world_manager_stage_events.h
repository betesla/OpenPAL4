#pragma once

#include <array>
#include <bit>
#include <cstdint>

namespace pal4 {

class IWorldManagerStageEventRuntime {
public:
    virtual ~IWorldManagerStageEventRuntime() = default;
    [[nodiscard]] virtual std::uint32_t DialogData(
        std::uint32_t event_args) = 0;
    [[nodiscard]] virtual std::uint32_t ReadWord(
        std::uint32_t address) = 0;
    virtual void ActivateActor(std::uint32_t actor,
                               std::uint32_t camera_argument,
                               std::uint32_t actor_data) = 0;
    virtual void LeaveActor(std::uint32_t actor,
                            const std::array<std::uint32_t, 3>& values,
                            std::uint32_t mode) = 0;
};

class WorldManagerStageEvents final {
public:
    // Original WorldManager leave event moves the retained child to exactly
    // (positive zero, FLT_MAX, positive zero); this is not a general bounds
    // or non-finite-position test. A later join/position update re-enables it.
    static constexpr std::array<std::uint32_t,3> kLeftStagePositionBits{0u,0x7f7fffffu,0u};
    [[nodiscard]] static constexpr bool IsLeftStagePosition(const std::array<float,3>& position) noexcept {
        return std::bit_cast<std::uint32_t>(position[0])==kLeftStagePositionBits[0] &&
               std::bit_cast<std::uint32_t>(position[1])==kLeftStagePositionBits[1] &&
               std::bit_cast<std::uint32_t>(position[2])==kLeftStagePositionBits[2];
    }
    // Typed owners share the original event/child/null sequencing without
    // manufacturing a 32-bit WorldManager memory image.
    template<class Services> static void JoinResolved(Services& services) {
        const auto actor=services.EventActor();
        if(!actor)return;
        const auto child=services.Model(actor);
        if(!child)return;
        services.Activate(child);
    }
    template<class Services> static void LeaveResolved(Services& services) {
        const auto actor=services.EventActor();
        if(!actor)return;
        const auto child=services.Model(actor);
        if(!child)return;
        services.Position(child,kLeftStagePositionBits,0u);
    }
    // WorldManager's existing embedded scene starts at+116.
    static void JoinScene(std::uint32_t scene,std::uint32_t event_args,
                          IWorldManagerStageEventRuntime& runtime);
    static void JoinWrapper(std::uint32_t manager,
                            std::uint32_t event_args,
                            IWorldManagerStageEventRuntime& runtime);
    static void Join(std::uint32_t manager, std::uint32_t event_args,
                     IWorldManagerStageEventRuntime& runtime);
    static void LeaveWrapper(std::uint32_t manager,
                             std::uint32_t event_args,
                             IWorldManagerStageEventRuntime& runtime);
    static void Leave(std::uint32_t manager, std::uint32_t event_args,
                      IWorldManagerStageEventRuntime& runtime);
};

}  // namespace pal4
