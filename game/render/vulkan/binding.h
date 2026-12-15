#pragma once

namespace pal4::portable { struct ChapterHost; class RenderBackend; }
namespace pal4::vulkan {
class Host;

// The host and backend must outlive ChapterHost and its scene resources.
// This binds the real shared chapter renderer only; callers must separately
// supply a Vulkan backend with actual scene/actor/effect factories and CG.
void BindChapterRenderer(portable::ChapterHost&, portable::RenderBackend&, Host&, bool logicalCanvas=false, bool disableShadows=false);
}
