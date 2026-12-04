#include "core/saves/save_camera_restore.h"

#include <array>
#include <stdexcept>

namespace pal4::portable {
namespace {

const BinaryXmlAttribute* Find(const BinaryXmlNode& node,
                               std::string_view name) {
    return node.FindAttribute(name);
}

}  // namespace

void RestoreSavedCameraManager(const GameSaveAfterInventoryState& save,
                               GameCameraSystem& cameras) {
    const auto& node = save.camera_manager;
    if (node.name != "CAM_MGR")
        throw std::invalid_argument("saved camera manager node is not CAM_MGR");

    const auto* mode_attribute = Find(node, "current-camera-mode");
    const auto mode = mode_attribute ? mode_attribute->ToInt(0u) : 0u;
    // The original loader records the requested mode before asking the shared
    // mode table to apply it; an unavailable index leaves the prior table entry.
    static_cast<void>(cameras.SetMode(mode));

    auto parameters = cameras.Pose(0u);
    const auto* pitch_attribute = Find(node, "current-camera-PIT");
    const auto pitch = pitch_attribute
        ? pitch_attribute->ToFloat(parameters.angles[1])
        : parameters.angles[1];
    const auto* yaw_attribute = Find(node, "current-camera-YAW");
    const auto yaw = yaw_attribute
        ? yaw_attribute->ToFloat(parameters.angles[0])
        : parameters.angles[0];
    cameras.SetParameters(0u, parameters.target, {yaw, pitch, 0.0f},
                          parameters.requested_distance);
}

}  // namespace pal4::portable
