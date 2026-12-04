#pragma once
#include "core/effects/effect_playback.h"
#include "core/characters/pal_actor_control_invincibility.h"
#include "core/characters/pal_actor_control_frame.h"

namespace pal4::portable {
class ActorController;
// The playback owner must outlive this adapter and the controller effect.
class ControllerInvincibility final : public pal4::IActorControlInvincibilityRuntime,
                                     private pal4::IActorControlInvincibilityFrameRuntime {
public:
    ControllerInvincibility(ActorController&,EffectPlayback&);
    void Enable(float seconds,Point3 position);
    bool NeedsUpdate(std::uint32_t* handle) override;
    void Update(std::uint32_t* handle) override;
    void UpdatePosition(std::uint32_t* handle,std::uint32_t actor,Point3 position);
    // Called once after the host's outer frame gates and before status/UI.
    void Advance(float elapsed,std::uint32_t actor,Point3 position);
    void Clear();
private:
    bool DialogNeedsUpdate(std::uint32_t* handle) override{return NeedsUpdate(handle);}
    void UpdateDialog(std::uint32_t* handle) override{Update(handle);}
    void UpdateEffectProperties(std::uint32_t* handle,std::uint32_t actor,bool&) override;
    pal4::ActorControlEffectCreation CreateEffect(std::string_view,std::uint32_t,std::uint32_t,std::uint32_t) override;
    void Check(const std::uint32_t*) const;
    ActorController& controller_;
    EffectPlayback& playback_;
    Point3 position_{};
};
}
