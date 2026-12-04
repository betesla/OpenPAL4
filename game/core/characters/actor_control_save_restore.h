#pragma once

#include "core/characters/pal_actor_control_config_initializer.h"

namespace pal4 {
struct BinaryXmlNode;
}

namespace pal4::portable {

// All scene services used by the original 0x427160 load callback are
// mandatory. Implementations must resolve the live ChapterHost actor,
// minimap, movement, floor, camera, audio and controller owners.
class IActorControlSaveRestoreRuntime :
    public pal4::IActorControlConfigInitRuntime {
public:
    ~IActorControlSaveRestoreRuntime() override = default;
    [[nodiscard]] virtual std::uint32_t ReadWord(std::uint32_t address) override = 0;
    [[nodiscard]] virtual std::uint32_t MinimapManager() override = 0;
    virtual void AddIcon(std::uint32_t manager, std::string_view name,
                         std::uint32_t index, std::string_view texture,
                         std::uint32_t first_flag,
                         std::uint32_t second_flag) override = 0;
    virtual void SetActiveIcon(std::uint32_t manager, std::string_view name,
                               std::uint32_t index) override = 0;
    virtual void UpdateGrid(std::uint32_t manager, std::uint32_t position,
                            std::uint32_t grid_state) override = 0;
    [[nodiscard]] virtual long double ActorScale(std::uint32_t actor) override = 0;
    [[nodiscard]] virtual std::uint32_t MovementAdapter() override = 0;
    virtual void UpdateMovement(std::uint32_t adapter, std::uint32_t position,
                                float first, float second,
                                std::uint32_t flag) override = 0;
    [[nodiscard]] virtual std::uint32_t FloorAttributeManager() override = 0;
    virtual void UpdateFloorAttributes(std::uint32_t manager) override = 0;
    [[nodiscard]] virtual std::uint32_t CameraSubsystem() override = 0;
    [[nodiscard]] virtual std::uint32_t ActiveCamera(
        std::uint32_t subsystem) override = 0;
    [[nodiscard]] virtual pal4::ActorControlAudioPoint ReadPoint(
        std::uint32_t address) override = 0;
    [[nodiscard]] virtual std::uint32_t AudioManager() override = 0;
    [[nodiscard]] virtual std::uint32_t AudioDriver(
        std::uint32_t manager) override = 0;
    virtual void SetAudioPosition(
        std::uint32_t driver,
        const pal4::ActorControlAudioPoint& point) override = 0;
    virtual void SetAudioOrientation(
        std::uint32_t driver,
        const pal4::ActorControlAudioPoint& direction,
        const pal4::ActorControlAudioPoint& up) override = 0;
    virtual void ProcessInput(pal4::PalActorControlState& state) override = 0;
    virtual void ProcessInputAndClearVector(
        pal4::PalActorControlState& state) override = 0;
    [[nodiscard]] virtual std::uint32_t ControllerAccess() override = 0;
    virtual void ResetAndSync(std::uint32_t access,
                              std::uint32_t flag) override = 0;
};

// Applies the trailing Actor-Controller node from an already decoded 1.1
// GameSaveAfterInventoryState through the original config initializer.
[[nodiscard]] std::uint8_t RestoreActorControlSaveConfig(
    pal4::PalActorControlState& control,
    const pal4::BinaryXmlNode& document,
    IActorControlSaveRestoreRuntime& runtime);

}  // namespace pal4::portable
