#include "core/combat/combat_camera_provider.h"
#include "core/session/view_lease.h"
#include "core/effects/battle_look.h"

#include <stdexcept>
#include <utility>

namespace pal4::portable {

CombatCameraProvider::Activation::Activation(
    CombatCameraProvider& owner, bool previous) noexcept
    : owner_(&owner), previous_(previous) {}

CombatCameraProvider::Activation::Activation(Activation&& other) noexcept
    : owner_(std::exchange(other.owner_, nullptr)), previous_(other.previous_) {}

CombatCameraProvider::Activation::~Activation() {
    if (owner_) owner_->active_ = previous_;
}

CombatCameraProvider::CombatCameraProvider(GameCameraSystem& cameras) noexcept
    : cameras_(cameras) {}

std::uint32_t CombatCameraProvider::Setup() {
    if (active_) throw std::logic_error("cannot configure active CombatCamera");
    return pal4::CombatCameraAccess::Setup(*this);
}

std::uint32_t CombatCameraProvider::Current() {
    return pal4::CombatCameraAccess::Current(*this);
}

CombatCameraProvider::Activation CombatCameraProvider::Activate() noexcept {
    const bool previous = active_;
    active_ = true;
    return Activation(*this, previous);
}

bool CombatCameraProvider::Active() const noexcept { return active_; }

void CombatCameraProvider::SelectCamera(bool quick) {
    if (active_) throw std::logic_error("cannot select Combat scene camera during a frame");
    selected_index_ = quick ? 0u : 2u;
}

std::uint32_t CombatCameraProvider::SelectedCamera() const noexcept {
    return selected_index_ == 0u ? kMainCameraToken : kCameraToken;
}

void CombatCameraProvider::RequireActive() const {
    if (!active_) throw std::logic_error("CombatCamera is not active");
}

GameCameraPose CombatCameraProvider::Pose() const {
    RequireActive();
    return cameras_.Pose(selected_index_);
}

RenderCamera CombatCameraProvider::RenderPose(float aspect) const {
    RequireActive();
    if(combatViewLease && combatViewLease->owner==this && combatViewLease->actor)
        return combatViewLease->camera;
    // Use the same fit for the world, effects and pointer picking in both
    // full and quick battle (the latter borrows MainCamera).
    auto pose=cameras_.RenderPose(aspect, selected_index_,
                                  GameCameraFit::preserve_vertical_widescreen);
    if(battleLook && battleLook->owner==this && selected_index_==2 && battleLook->camera.active())
        return battleLook->camera.sample(pose);
    return pose;
}

std::array<float, 16> CombatCameraProvider::Matrix(float aspect) const {
    RequireActive();
    if(combatViewLease && combatViewLease->owner==this && combatViewLease->actor)
        return combatViewLease->matrix;
    if(battleLook && battleLook->owner==this && selected_index_==2 && battleLook->camera.active())
        return CombatPulse::matrix(RenderPose(aspect));
    return cameras_.Matrix(aspect, selected_index_,
                            GameCameraFit::preserve_vertical_widescreen);
}

void CombatCameraProvider::Update(float elapsed, const Scene& world) {
    RequireActive();
    cameras_.UpdateCamera(selected_index_, elapsed, world);
}

std::uint32_t CombatCameraProvider::CameraManager() { return kManagerToken; }

std::uint32_t CombatCameraProvider::FindCamera(
    std::uint32_t manager, std::string_view name) {
    if (manager != kManagerToken)
        throw std::invalid_argument("unknown portable camera manager token");
    return name == "CombatCamera" ? kObjectToken : 0;
}

std::uint32_t CombatCameraProvider::InternalCamera(
    std::uint32_t camera_object) {
    if (camera_object != kObjectToken)
        throw std::invalid_argument("unknown portable camera object token");
    return kCameraToken;
}

void CombatCameraProvider::RequireCamera(std::uint32_t camera,
                                         std::uint32_t update) const {
    if (camera != kCameraToken)
        throw std::invalid_argument("unknown portable CombatCamera token");
    if (update != 1)
        throw std::invalid_argument("unsupported CombatCamera update mode");
}

void CombatCameraProvider::SetPosition(std::uint32_t camera,
                                       std::array<float, 3> position,
                                       std::uint32_t update) {
    RequireCamera(camera, update);
    const auto pose = cameras_.Pose(2);
    cameras_.SetParameters(2, position, pose.angles, pose.requested_distance);
}

void CombatCameraProvider::SetDistance(std::uint32_t camera, float distance,
                                       std::uint32_t update) {
    RequireCamera(camera, update);
    const auto pose = cameras_.Pose(2);
    cameras_.SetParameters(2, pose.target, pose.angles, distance);
}

std::uint32_t CombatCameraProvider::SetAngles(
    std::uint32_t camera, std::array<float, 3> angles,
    std::uint32_t update) {
    RequireCamera(camera, update);
    const auto pose = cameras_.Pose(2);
    cameras_.SetParameters(2, pose.target, angles, pose.requested_distance);
    return kCameraToken;
}

}  // namespace pal4::portable
