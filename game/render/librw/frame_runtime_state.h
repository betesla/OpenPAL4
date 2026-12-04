#pragma once
#include "core/effects/render_frame_runtime_state.h"
#include <span>
namespace rw {struct Frame;}
namespace pal4::portable {class ShadowLight;}
namespace pal4::graphics {
class LibrwDevice;class LibrwSceneRenderer;class LibrwActorRenderer;
struct ShadowFrameOwner {
    LibrwActorRenderer* actor{};
    const portable::ShadowLight* light{};
    std::array<rw::Frame*,2> cameras{};
};
portable::RenderFrameRuntimeState CaptureFrameRuntimeState(const LibrwDevice&,
    std::span<LibrwSceneRenderer* const>,std::span<LibrwActorRenderer* const>,std::span<const ShadowFrameOwner> = {});
void RestoreFrameRuntimeState(LibrwDevice&,const portable::RenderFrameRuntimeState&,
    std::span<LibrwSceneRenderer* const>,std::span<LibrwActorRenderer* const>,std::span<const ShadowFrameOwner> = {});
}
