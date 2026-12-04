#include "core/characters/player_actor_control_save_restore.h"
#include "ui/game/minimap.h"

#include "core/session/game_session.h"
#include "core/scene/scene_movement.h"
#include "core/characters/pal_actor_control.h"

#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kMinimapToken = 0x70000001u;
constexpr std::uint32_t kMovementToken = 0x70000002u;
constexpr std::uint32_t kFloorToken = 0x70000003u;
constexpr std::uint32_t kCameraSubsystemToken = 0x70000004u;
constexpr std::uint32_t kCameraToken = 0x70001000u;
constexpr std::uint32_t kAudioManagerToken = 0x70000005u;
constexpr std::uint32_t kAudioDriverToken = 0x70000006u;
constexpr std::uint32_t kControllerToken = 0x70000007u;

void Require(bool value, const char* message) {
    if (!value) throw std::logic_error(message);
}
}  // namespace

ChapterActorControlSaveRestoreRuntime::ChapterActorControlSaveRestoreRuntime(
    ChapterHost& host, IChapterActorControlAudioListener& audio_listener)
    : host_(host), audio_listener_(audio_listener) {
    Require(host_.controller.Initialized(),
            "saved actor-control restore requires an initialized controller");
    Require(host_.players.Prepared() && host_.arena && host_.game_movement &&
                host_.floor_attributes && host_.game_camera && host_.minimap &&
                host_.ready_input,
            "saved actor-control restore requires live ChapterHost scene owners");
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::SelectedActor() const {
    const auto actor = host_.controller.OriginalState().words[1];
    Require(actor != 0u, "saved actor-control restore has no selected actor");
    const auto index = actor - 1u;
    Require(index < host_.players.Slots().size() &&
                host_.players.Slots()[index].active &&
                host_.players.Slots()[index].actor,
            "saved actor-control token does not resolve to a live player");
    return actor;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::ResolvePlayerAddress(
    std::uint32_t address, std::uint32_t offset) const {
    const auto actor = SelectedActor();
    Require(address == actor + offset,
            "saved actor-control address is outside the selected player");
    return actor - 1u;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::ReadWord(
    std::uint32_t address) {
    const auto index = ResolvePlayerAddress(address, 0x1f0u);
    return host_.players.Slots()[index].active ? 1u : 0u;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::MinimapManager() {
    Require(host_.minimap != nullptr, "saved actor-control minimap is missing");
    return kMinimapToken;
}

void ChapterActorControlSaveRestoreRuntime::AddIcon(
    std::uint32_t manager, std::string_view name, std::uint32_t index,
    std::string_view texture, std::uint32_t first_flag,
    std::uint32_t second_flag) {
    Require(manager == kMinimapToken && name == "LeadingRole" && index == 0u &&
                texture == "actor.png" && first_flag == 0u && second_flag == 0u,
            "saved actor-control minimap icon contract mismatch");
    // The portable SceneMinimap constructs the real player icon with its image
    // owner. A scene without the files has a separately verified original-data
    // absence branch; it must not synthesize an icon or a minimap layer.
    if (!host_.minimap->ActiveImage() && !host_.minimap->PlayerImage() &&
        host_.minimap_absence_verified) {
        leading_role_registered_ = true;
        return;
    }
    Require(host_.minimap->ActiveImage() && host_.minimap->PlayerImage(),
            "saved actor-control minimap icon resources are unavailable");
    leading_role_registered_ = true;
}

void ChapterActorControlSaveRestoreRuntime::SetActiveIcon(
    std::uint32_t manager, std::string_view name, std::uint32_t index) {
    Require(manager == kMinimapToken && name == "LeadingRole" && index == 0u &&
                leading_role_registered_,
            "saved actor-control minimap active icon contract mismatch");
    leading_role_active_ = true;
}

void ChapterActorControlSaveRestoreRuntime::UpdateGrid(
    std::uint32_t manager, std::uint32_t position, std::uint32_t grid_state) {
    Require(manager == kMinimapToken && leading_role_active_,
            "saved actor-control minimap update before icon activation");
    const auto index = ResolvePlayerAddress(position, 0xacu);
    Require(grid_state == SelectedActor() + 0xa0u,
            "saved actor-control minimap rotation address mismatch");
    const auto& player = host_.players.Slots()[index];
    if (!host_.minimap->ActiveImage() && !host_.minimap->PlayerImage() &&
        host_.minimap_absence_verified)
        return;
    host_.minimap->UpdatePlayer(player.position, player.rotation);
}

long double ChapterActorControlSaveRestoreRuntime::ActorScale(
    std::uint32_t actor) {
    Require(actor == SelectedActor(), "saved actor-control scale actor mismatch");
    const auto sphere = ActorBindSphere(
        *host_.players.Slots()[actor - 1u].actor);
    Require(sphere.has_value(), "saved actor-control actor bounds are unavailable");
    // Original 443F80 reads actor+0xDC, which is the model bounds radius here,
    // and doubles it before movement ranges are derived.
    return static_cast<long double>((*sphere)[3]) * 2.0L;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::MovementAdapter() {
    Require(host_.game_movement != nullptr,
            "saved actor-control movement adapter is missing");
    return kMovementToken;
}

void ChapterActorControlSaveRestoreRuntime::UpdateMovement(
    std::uint32_t adapter, std::uint32_t position, float first, float second,
    std::uint32_t flag) {
    Require(adapter == kMovementToken && flag == 1u,
            "saved actor-control movement contract mismatch");
    const auto index = ResolvePlayerAddress(position, 0xacu);
    const auto& player = host_.players.Slots()[index];
    Require(host_.game_movement->SelectAndUpdate(player.position, first, second),
            "saved actor-control player has no movement surface");
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::FloorAttributeManager() {
    Require(host_.floor_attributes && host_.arena,
            "saved actor-control floor attributes are missing");
    return kFloorToken;
}

void ChapterActorControlSaveRestoreRuntime::UpdateFloorAttributes(
    std::uint32_t manager) {
    Require(manager == kFloorToken,
            "saved actor-control floor attribute token mismatch");
    const auto hit = host_.game_movement->LastHit();
    Require(hit.has_value() &&
                hit->triangle < host_.arena->collision.floor.size(),
            "saved actor-control floor query returned an invalid triangle");
    host_.floor_attributes->Update(
        host_.arena->collision.floor.at(hit->triangle));
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::CameraSubsystem() {
    Require(host_.game_camera != nullptr,
            "saved actor-control camera subsystem is missing");
    return kCameraSubsystemToken;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::ActiveCamera(
    std::uint32_t subsystem) {
    Require(subsystem == kCameraSubsystemToken,
            "saved actor-control camera subsystem token mismatch");
    return kCameraToken;
}

pal4::ActorControlAudioPoint ChapterActorControlSaveRestoreRuntime::ReadPoint(
    std::uint32_t address) {
    Require(address == kCameraToken + 0x74u ||
                address == kCameraToken + 0x50u,
            "saved actor-control camera point address mismatch");
    const auto pose = host_.game_camera->Pose();
    return address == kCameraToken + 0x74u ? pose.eye : pose.forward;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::AudioManager() {
    return kAudioManagerToken;
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::AudioDriver(
    std::uint32_t manager) {
    Require(manager == kAudioManagerToken,
            "saved actor-control audio manager token mismatch");
    return kAudioDriverToken;
}

void ChapterActorControlSaveRestoreRuntime::SetAudioPosition(
    std::uint32_t driver, const pal4::ActorControlAudioPoint& point) {
    Require(driver == kAudioDriverToken,
            "saved actor-control audio driver token mismatch");
    audio_listener_.SetPosition(point);
}

void ChapterActorControlSaveRestoreRuntime::SetAudioOrientation(
    std::uint32_t driver, const pal4::ActorControlAudioPoint& direction,
    const pal4::ActorControlAudioPoint& up) {
    Require(driver == kAudioDriverToken,
            "saved actor-control audio driver token mismatch");
    audio_listener_.SetOrientation(direction, up);
}

void ChapterActorControlSaveRestoreRuntime::ProcessInput(
    pal4::PalActorControlState& state) {
    Require(&state == &host_.controller.OriginalState(),
            "saved actor-control input state mismatch");
    ProcessChapterLoadedControlInput(host_, false);
}

void ChapterActorControlSaveRestoreRuntime::ProcessInputAndClearVector(
    pal4::PalActorControlState& state) {
    Require(&state == &host_.controller.OriginalState(),
            "saved actor-control input state mismatch");
    ProcessChapterLoadedControlInput(host_, true);
}

std::uint32_t ChapterActorControlSaveRestoreRuntime::ControllerAccess() {
    Require(host_.controller.Initialized(),
            "saved actor-control controller owner is missing");
    return kControllerToken;
}

void ChapterActorControlSaveRestoreRuntime::ResetAndSync(
    std::uint32_t access, std::uint32_t flag) {
    Require(access == kControllerToken && flag == 1u,
            "saved actor-control reset contract mismatch");
    ResetChapterLoadedControl(host_);
}

}  // namespace pal4::portable
