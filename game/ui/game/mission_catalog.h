#pragma once
#include "core/resources/original_database.h"
#include "ui/game/mission_window_list.h"
#include "core/scripting/script.h"

namespace pal4::portable {
// Source records and the live script globals are borrowed for this operation.
// Selection/order/threshold rules remain GameDataMissionAssignment's responsibility.
MissionRecordSlots AssignedMissions(std::span<const OriginalMission>,const ScriptGlobals&);
}
