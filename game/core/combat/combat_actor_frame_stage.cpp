#include "core/combat/combat_actor_frame_stage.h"
#include "core/combat/combat_stage_entry.h"

namespace pal4::portable {
CombatActorFrameStage::CombatActorFrameStage(CombatStageEntry& stage):stage_(stage){}
void CombatActorFrameStage::VisitPlayers(const std::function<void(std::uint32_t)>& visitor){stage_.VisitPlayers(visitor);}
void CombatActorFrameStage::VisitMonsters(const std::function<void(std::uint32_t)>& visitor){stage_.VisitMonsters(visitor);}
}
