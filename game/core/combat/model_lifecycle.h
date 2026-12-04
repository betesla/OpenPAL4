#pragma once
#include "core/combat/combat_model_binding.h"

namespace pal4::portable {
class ChapterCombatSystemOwner;
class CombatSceneRender;

// Borrows the actual system and renderer; both must outlive the model pool.
class ChapterCombatModelLifecycle final : public ICombatModelLifecycle {
public:
    ChapterCombatModelLifecycle(ChapterCombatSystemOwner&,CombatSceneRender&);
    bool CombatInactive() const override;
    void InitializeFrame(Actor&,ActorPlayback&) override;
    void DisableCamera(Actor&,ActorPlayback&) override;
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t parent) override;
    Matrix SetScale(Actor&,std::array<float,3>) override;
    ActorRenderer& Renderer(Actor&) override;
private:
    ChapterCombatSystemOwner& system_;CombatSceneRender& render_;
};
}
