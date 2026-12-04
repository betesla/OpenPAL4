#pragma once

#include "core/combat/combat_camera_access.h"
#include "core/objects/game_camera.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace pal4::portable {

// Adapts the shared named-camera contract to the camera created as slot 2 by
// CameraSystemInitializer. The returned values are logical tokens, never
// native pointers or reconstructed game addresses.
class CombatCameraProvider final : public pal4::ICombatCameraRuntime {
public:
    static constexpr std::uint32_t kManagerToken = 1;
    static constexpr std::uint32_t kObjectToken = 2;
    static constexpr std::uint32_t kCameraToken = 3;
    static constexpr std::uint32_t kMainCameraToken = 4;

    class Activation final {
    public:
        Activation(const Activation&) = delete;
        Activation& operator=(const Activation&) = delete;
        Activation(Activation&& other) noexcept;
        Activation& operator=(Activation&&) = delete;
        ~Activation();

    private:
        friend class CombatCameraProvider;
        Activation(CombatCameraProvider& owner, bool previous) noexcept;
        CombatCameraProvider* owner_{};
        bool previous_{};
    };

    explicit CombatCameraProvider(GameCameraSystem& cameras) noexcept;

    [[nodiscard]] std::uint32_t Setup();
    [[nodiscard]] std::uint32_t Current();
    [[nodiscard]] Activation Activate() noexcept;
    [[nodiscard]] bool Active() const noexcept;
    // 58B270 selects MainCamera for quick combat, CombatCamera otherwise.
    // Selection persists outside render activation and cannot change mid-frame.
    void SelectCamera(bool quick);
    [[nodiscard]] std::uint32_t SelectedCamera() const noexcept;
    [[nodiscard]] GameCameraPose Pose() const;
    [[nodiscard]] RenderCamera RenderPose(float aspect) const;
    [[nodiscard]] std::array<float, 16> Matrix(float aspect) const;
    void Update(float elapsed, const Scene& world);

    [[nodiscard]] std::uint32_t CameraManager() override;
    [[nodiscard]] std::uint32_t FindCamera(
        std::uint32_t manager, std::string_view name) override;
    [[nodiscard]] std::uint32_t InternalCamera(
        std::uint32_t camera_object) override;
    void SetPosition(std::uint32_t camera, std::array<float, 3> position,
                     std::uint32_t update) override;
    void SetDistance(std::uint32_t camera, float distance,
                     std::uint32_t update) override;
    [[nodiscard]] std::uint32_t SetAngles(
        std::uint32_t camera, std::array<float, 3> angles,
        std::uint32_t update) override;

private:
    void RequireActive() const;
    void RequireCamera(std::uint32_t camera, std::uint32_t update) const;

    GameCameraSystem& cameras_;
    bool active_{};
    std::size_t selected_index_{2};
};

}  // namespace pal4::portable
