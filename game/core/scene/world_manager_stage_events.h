#pragma once

#include <array>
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
        services.Position(child,std::array<std::uint32_t,3>{0u,0x7f7fffffu,0u},0u);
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
