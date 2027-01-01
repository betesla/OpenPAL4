#pragma once
#include <functional>
namespace pal4::portable {
struct ChapterHost;
class RenderDevice;
// A loan for one explicitly entered room only. There is no replacement
// of the chapter's game arena, save location, collision or script owner.
inline thread_local bool (*storyRoomDraw)(ChapterHost&,int,int,const std::function<void(RenderDevice&)>&){};
}
