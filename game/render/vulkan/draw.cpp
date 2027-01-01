#include "core/session/game_session.h"
#include "core/session/render_frame.h"
#ifdef PAL4_VULKAN_SCENE_INSPECTOR
#include "scene_inspector.h"
#endif
#include <functional>
#include <stdexcept>

namespace pal4::sdl_game {
using namespace portable;
void DrawChapter(ChapterHost& session,float step,int width,int height,const std::function<void(RenderDevice&)>& compose){
    if(!session.arena)return;
    if(!session.scene_renderer)throw std::logic_error("Vulkan chapter requires the portable scene renderer");
    if(width<=0)width=session.width;if(height<=0)height=session.height;
    const auto viewProjection=PrepareChapterRenderFrame(session,step);
#ifdef PAL4_VULKAN_SCENE_INSPECTOR
    if(SceneInspectionEnabled() && !SceneViewActive()){
        const auto& area=session.arena->description;
        SceneViewScope view(area.world+"/"+area.scene,"main");
        DrawChapterSceneModels(session,width,height,viewProjection,compose);
        view.Publish();
        return;
    }
#endif
    DrawChapterSceneModels(session,width,height,viewProjection,compose);
}
void DrawChapter(ChapterHost& session,float step,int width,int height){DrawChapter(session,step,width,height,{});}
}
