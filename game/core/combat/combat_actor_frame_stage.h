#pragma once
#include "core/combat/combat_actor_frame_update.h"

namespace pal4::portable {
class CombatStageEntry;

// Borrows the real stage owner, which must outlive this adapter.
class CombatActorFrameStage final : public ICombatActorFrameStage {
public:
    explicit CombatActorFrameStage(CombatStageEntry& stage);
    void VisitPlayers(const std::function<void(std::uint32_t)>& visitor) override;
    void VisitMonsters(const std::function<void(std::uint32_t)>& visitor) override;
private:
    CombatStageEntry& stage_;
};
}
