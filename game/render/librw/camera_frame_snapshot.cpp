#include "render/librw/librw_camera_frame_snapshot.h"

#include <stdexcept>
#include <new>

namespace pal4::graphics {

LibrwCameraFrameSnapshot::LibrwCameraFrameSnapshot(LibrwDevice& device)
    : device_(device) {
    RequireIdleCamera();
    camera_ = device_.camera();
    if (!camera_ || !camera_->getFrame())
        throw std::logic_error("camera frame snapshot requires the actual device camera frame");
    target_frame_ = camera_->getFrame();
    snapshot_ = target_frame_->cloneHierarchy();
    if (!snapshot_)
        throw std::bad_alloc();
}

LibrwCameraFrameSnapshot::~LibrwCameraFrameSnapshot() {
    if (!snapshot_) return;
    try {
        if (!restored_) Restore();
        Destroy();
    } catch (...) {
        std::terminate();
    }
}

void LibrwCameraFrameSnapshot::RequireIdleCamera() const {
    if (!device_.contextCurrent() || !device_.resourceChangesAllowed())
        throw std::logic_error("camera frame snapshot requires an idle current librw device");
}

void LibrwCameraFrameSnapshot::Restore() {
    if (restored_) return;
    RequireIdleCamera();
    if (!camera_ || device_.camera() != camera_ ||
        camera_->getFrame() != target_frame_ || !snapshot_)
        throw std::logic_error("camera frame snapshot owner changed before restore");
    target_frame_->transform(&snapshot_->matrix, rw::COMBINEREPLACE);
    target_frame_->updateObjects();
    restored_ = true;
}

const rw::Matrix& LibrwCameraFrameSnapshot::SnapshotMatrix() const {
    if (!snapshot_)
        throw std::logic_error("camera frame snapshot matrix has been destroyed");
    return snapshot_->matrix;
}

void LibrwCameraFrameSnapshot::Destroy() {
    if (!snapshot_) return;
    if (!device_.contextCurrent() || !device_.resourceChangesAllowed())
        throw std::logic_error("camera frame snapshot destruction requires an idle current device");
    snapshot_->destroyHierarchy();
    snapshot_ = nullptr;
}

bool LibrwCameraFrameSnapshot::Restored() const noexcept { return restored_; }

}  // namespace pal4::graphics
