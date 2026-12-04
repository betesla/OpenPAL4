#pragma once

#include "core/characters/actor_control_save_restore.h"

namespace pal4::portable {

struct ChapterHost;

// The ChapterHost adapter must be given its actual audio listener state owner.
// Restoring that state does not establish platform spatial-audio output support.
// A caller must not substitute a no-op listener or report it as device output.
class IChapterActorControlAudioListener {
public:
    virtual ~IChapterActorControlAudioListener() = default;
    virtual void SetPosition(const pal4::ActorControlAudioPoint& position) = 0;
    virtual void SetOrientation(
        const pal4::ActorControlAudioPoint& direction,
        const pal4::ActorControlAudioPoint& up) = 0;
};

// Binds the original 0x427160 save-load initializer to one live ChapterHost.
// Tokens are adapter-local identities; they never expose native addresses.
class ChapterActorControlSaveRestoreRuntime final :
    public IActorControlSaveRestoreRuntime {
public:
    ChapterActorControlSaveRestoreRuntime(
        ChapterHost& host, IChapterActorControlAudioListener& audio_listener);

    std::uint32_t ReadWord(std::uint32_t address) override;
    std::uint32_t MinimapManager() override;
    void AddIcon(std::uint32_t manager, std::string_view name,
                 std::uint32_t index, std::string_view texture,
                 std::uint32_t first_flag, std::uint32_t second_flag) override;
    void SetActiveIcon(std::uint32_t manager, std::string_view name,
                       std::uint32_t index) override;
    void UpdateGrid(std::uint32_t manager, std::uint32_t position,
                    std::uint32_t grid_state) override;
    long double ActorScale(std::uint32_t actor) override;
    std::uint32_t MovementAdapter() override;
    void UpdateMovement(std::uint32_t adapter, std::uint32_t position,
                        float first, float second,
                        std::uint32_t flag) override;
    std::uint32_t FloorAttributeManager() override;
    void UpdateFloorAttributes(std::uint32_t manager) override;
    std::uint32_t CameraSubsystem() override;
    std::uint32_t ActiveCamera(std::uint32_t subsystem) override;
    pal4::ActorControlAudioPoint ReadPoint(std::uint32_t address) override;
    std::uint32_t AudioManager() override;
    std::uint32_t AudioDriver(std::uint32_t manager) override;
    void SetAudioPosition(
        std::uint32_t driver,
        const pal4::ActorControlAudioPoint& point) override;
    void SetAudioOrientation(
        std::uint32_t driver,
        const pal4::ActorControlAudioPoint& direction,
        const pal4::ActorControlAudioPoint& up) override;
    void ProcessInput(pal4::PalActorControlState& state) override;
    void ProcessInputAndClearVector(
        pal4::PalActorControlState& state) override;
    std::uint32_t ControllerAccess() override;
    void ResetAndSync(std::uint32_t access, std::uint32_t flag) override;

private:
    std::uint32_t SelectedActor() const;
    std::uint32_t ResolvePlayerAddress(std::uint32_t address,
                                      std::uint32_t offset) const;

    ChapterHost& host_;
    IChapterActorControlAudioListener& audio_listener_;
    bool leading_role_registered_{};
    bool leading_role_active_{};
};

}  // namespace pal4::portable
