#include "core/session/game_session.h"
#include "core/scene/game_scene_renderer.h"
#include <stdexcept>
namespace pal4::portable {
void BindChapterPlayerActor(ChapterHost& session,std::uint32_t index,std::uint32_t scene_type){
    if(!session.players.Prepared()||index>=4)throw std::logic_error("chapter player binding requires its actual roster");
    session.controller.SelectActor(index,scene_type);
    const auto& selected=session.players.Slots()[index];session.instance_scene=selected.actor->mesh;
    session.clip=-1;
    for(std::size_t i=0;i<selected.actor->clips.size();++i)if(selected.actor->clips[i].name==selected.animation)session.clip=static_cast<int>(i);
    if(session.scene_renderer){
        if(!session.arena_source)throw std::logic_error("chapter player binding requires original resource source");
        session.scene_renderer->BindPlayerResource(index,session.players,*session.arena_source);
    }else{
        session.player_render_clip.Sample(*selected.actor,session.clip,0,session.instance_scene.vertices);
        UploadChapterPlayerGraphics(session,session.instance_scene);
    }
    session.animation_start=ChapterClock::now();
}
}
