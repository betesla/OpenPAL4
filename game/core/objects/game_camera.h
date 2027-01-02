#pragma once
#include "core/scene/scene.h"
#include "core/effects/render_device.h"
#include <memory>
#include <iosfwd>
#include <functional>

namespace pal4::portable {
// 原GameConfigInitializer默认值；后台SDK相机对照见COMBAT_CAMERA.md。
struct GameCameraConfig {float near_clip{5},far_clip{44700},view_scale{0.5f};};
struct GameCameraPose {
    std::array<float,3> eye{},target{},right{},up{},forward{},angles{};
    float requested_distance{},distance{};
    bool collision{};
};
// Reuses the reconstructed PAL4 matrix, frustum and distance update algorithms.
// CPU camera state survives graphics-context loss. No RenderWare/OS pointers.
// The chapter camera keeps the authored 4:3 vertical coverage on wide output.
enum class GameCameraFit { original, preserve_vertical_widescreen };
class GameCameraSystem {
public:
    explicit GameCameraSystem(GameCameraConfig config={});
    ~GameCameraSystem();
    GameCameraSystem(const GameCameraSystem&)=delete;
    GameCameraSystem& operator=(const GameCameraSystem&)=delete;
    void SetCollision(bool enabled);
    using ObstacleProbe = std::function<bool(const std::array<float,6>& segment,
                                             float& limit,std::array<float,3>& point)>;
    void BindObstacleProbe(ObstacleProbe probe);
    bool HasObstacleProbe() const;
    void BindQuakeRandom(std::function<std::int32_t()> random);
    void InitializeQuake(float duration,float amplitude,float frequency);
    void SetQuakeActive(bool active);
    std::uint32_t ActiveCollisionWord() const;
    void SetActiveCollisionWord(std::uint32_t value);
    void SetParameters(std::size_t camera,std::array<float,3> target,std::array<float,3> yaw_pitch_roll,float distance);
    void SetTarget(std::size_t camera,std::array<float,3> target);
    // 原任务只读数值快照及参数边界；不公开可写对象或宿主地址。
    std::uint32_t TaskWord(std::size_t camera,std::uint32_t offset) const;
    void TrackVector(std::size_t camera,bool eye,std::array<float,3> value,std::uint32_t mode);
    void TrackScalar(std::size_t camera,unsigned parameter,float value,std::uint32_t mode);
    bool SetMode(unsigned index);
    unsigned Mode() const;
    void SetYaw(float yaw);
    void AdjustScriptAngles(std::array<float,3> delta,bool keep_target);
    void ApplyPlayerInput(std::uint32_t scene_type,float yaw_delta,float pitch_delta,int distance_steps);
    void Orbit(float yaw_delta,float pitch_delta,int distance_steps=0);
    void SetExplorationDistance(float distance);
    bool TracksBound() const;
    void Update(float elapsed,const Scene& world);
    // Updates one initialized camera object. Update() remains the MainCamera
    // path; named cameras are advanced explicitly by their owner.
    void UpdateCamera(std::size_t camera,float elapsed,const Scene& world);
    GameCameraPose Pose(std::size_t camera=0) const;
    // Last stored four environment segments, six IEEE-754 words per segment.
    std::array<std::uint32_t,24> EnvironmentSegmentWords(std::size_t camera=0) const;
    RenderCamera RenderPose(float aspect,std::size_t camera=0,
                            GameCameraFit fit=GameCameraFit::original) const;
    std::array<float,16> Matrix(float aspect,std::size_t camera=0,
                                GameCameraFit fit=GameCameraFit::original) const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
void WriteGameCameraReport(std::ostream& output,const GameCameraSystem& cameras);
} // namespace pal4::portable
