#pragma once

#include "render/librw/librw_device.h"

namespace pal4::graphics {

// Captures the actual active rw::Camera frame hierarchy. Restore writes the
// native cloned root matrix back to that same device camera, then synchronizes
// its frame objects before the next librw beginUpdate.
class LibrwCameraFrameSnapshot final {
public:
    explicit LibrwCameraFrameSnapshot(LibrwDevice&);
    ~LibrwCameraFrameSnapshot();
    LibrwCameraFrameSnapshot(const LibrwCameraFrameSnapshot&) = delete;
    LibrwCameraFrameSnapshot& operator=(const LibrwCameraFrameSnapshot&) = delete;

    [[nodiscard]] const rw::Matrix& SnapshotMatrix() const;
    void Restore();
    void Destroy();
    [[nodiscard]] bool Restored() const noexcept;

private:
    void RequireIdleCamera() const;

    LibrwDevice& device_;
    rw::Camera* camera_{};
    rw::Frame* target_frame_{};
    rw::Frame* snapshot_{};
    bool restored_{};
};

}  // namespace pal4::graphics
