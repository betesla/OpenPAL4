#pragma once

#include "core/objects/game_camera.h"
#include "core/characters/player_manager_save.h"

namespace pal4::portable {

// Apply the already parsed CAM_MGR section after the saved ARENA scene exists.
// Uses the same mode table and angle setter owners as normal camera updates.
void RestoreSavedCameraManager(const GameSaveAfterInventoryState& save,
                               GameCameraSystem& cameras);

}  // namespace pal4::portable
