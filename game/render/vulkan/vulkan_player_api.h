#pragma once
#include "core/session/game_session.h"
#include "core/scripting/script_state_name.h"
#include "../../app/sdl/sdl_clock.h"
#include "../../app/sdl/media.h"
#include "../../ui/rmlui/rmlui_player_views.h"
#include <SDL.h>
#include <functional>
namespace pal4::portable {class RenderDevice;}
namespace pal4::sdl_game {
inline const char* StateName(portable::ScriptState state){return portable::ScriptStateName(state);}
void DrawChapter(portable::ChapterHost&,float,int,int);
void DrawChapter(portable::ChapterHost&,float,int,int,const std::function<void(portable::RenderDevice&)>&);
}
