#pragma once
#include "core/characters/player.h"
#include "core/scene/world.h"
#include "core/characters/controller.h"
#include "core/scene/scene_ui.h"
namespace pal4::portable {
void LockPlayer(PlayerRoster& players,ActorController& controller,SceneUi& ui,
    IControllerResetServices& services,const std::function<void(std::uint32_t,std::string_view)>& select_animation);
void UnlockPlayer(PlayerRoster& players,ActorController& controller,SceneUi& ui,
    IControllerResetServices& services,const std::function<void(Point3,Point3)>& update_grid);
}
