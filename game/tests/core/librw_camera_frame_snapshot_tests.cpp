#include "render/librw/librw_backend.h"
#include "render/librw/librw_camera_frame_snapshot.h"
#include "core/combat/combat_camera_provider.h"

#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void Check(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}

std::array<std::uint32_t, 16> MatrixWords(const rw::Matrix& matrix) {
    std::array<std::uint32_t, 16> words{};
    static_assert(sizeof(matrix) == sizeof(words));
    std::memcpy(words.data(), &matrix, sizeof(matrix));
    return words;
}

void SnapshotRestoresTheLiveCombatDeviceCamera() {
    std::string error;
    auto backend = pal4::graphics::CreateOffscreenLibrwBackend(error);
    Check(bool(backend), error.empty() ? "offscreen librw device unavailable" : error);
    auto& device = dynamic_cast<pal4::graphics::LibrwDevice&>(backend->device());

    pal4::portable::GameCameraSystem cameras;
    pal4::portable::CombatCameraProvider combat_camera(cameras);
    Check(combat_camera.Setup() == pal4::portable::CombatCameraProvider::kCameraToken,
          "named CombatCamera did not initialize");
    auto activation = combat_camera.Activate();
    const auto combat = combat_camera.RenderPose(4.0f / 3.0f);
    Check(device.setCamera(combat, error), error);

    auto* native_camera = device.camera();
    Check(native_camera && native_camera->getFrame(),
          "librw device did not create its actual camera frame");
    auto* native_frame = native_camera->getFrame();
    const auto original = MatrixWords(native_frame->matrix);
    {
        pal4::graphics::LibrwCameraFrameSnapshot snapshot(device);
        const rw::V3d shift{25.0f, -11.0f, 53.0f};
        native_frame->translate(&shift, rw::COMBINEPOSTCONCAT);
        native_frame->updateObjects();
        Check(MatrixWords(native_frame->matrix) != original && !snapshot.Restored(),
              "camera mutation did not reach the real librw frame");
        snapshot.Restore();
        Check(snapshot.Restored() && MatrixWords(native_frame->matrix) == original,
              "camera snapshot failed to restore the actual frame transform");
    }

    Check(device.beginFrame({0, 0, 0, 255}, error), error);
    pal4::portable::SphereVisibility visibility{};
    const auto pose = combat_camera.Pose();
    const std::array<float, 4> center_sphere{
        pose.target[0] + pose.forward[0] * 100.0f,
        pose.target[1] + pose.forward[1] * 100.0f,
        pose.target[2] + pose.forward[2] * 100.0f, 1.0f};
    Check(device.classifySphere(center_sphere, visibility, error), error);
    Check(visibility == pal4::portable::SphereVisibility::inside,
          "librw beginUpdate did not consume the restored camera frame");
    Check(device.endFrame(error), error);
    Check(device.present(error), error);
    Check(device.CaptureCameraRuntimeState().pose == combat,
          "camera frame restoration changed the selected combat camera pose");
    static_cast<void>(activation);
}
}  // namespace

int main() {
    try {
        SnapshotRestoresTheLiveCombatDeviceCamera();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "librw live Combat camera frame snapshot and restore passed\n";
}
