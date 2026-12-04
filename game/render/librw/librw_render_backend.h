#pragma once
#include "core/effects/render_backend.h"
namespace pal4::graphics {
struct LibrwBackendOptions {
    bool d3d9_sample_centers{true};
    // PAL4 original main-frame D3D9 state. False only for historical fixtures.
    bool original_alpha_test{true};
};
// Platform composition only: host retains attachments and final presentation.
bool SetLibrwFramebuffer(portable::RenderBackend&,std::uint32_t,int width,int height,std::string& error);
// Platform reports a destroyed/lost native context, not a temporary unbind.
// Irreversible. Retire all resources/backend before creating the next device.
bool AbandonLibrwContext(portable::RenderBackend&) noexcept;
// Keeps the same compiled material pipeline used by this backend's scenes alive.
// The lease must be retired while the graphics context is current.
std::shared_ptr<void> AcquireLibrwMatFxPipeline(portable::RenderBackend&);
}
