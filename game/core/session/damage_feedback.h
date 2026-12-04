#pragma once
#include "core/characters/pal_actor_control_damage_feedback.h"

namespace pal4::portable {
// Actual camera and UI coordinate owners supply this boundary. A missing
// matching projection must fail before the damage algorithm changes HP.
class IChapterDamageProjection {
public:
    virtual ~IChapterDamageProjection()=default;
    virtual void RequireReady() const=0;
    virtual std::uint32_t ActiveCamera() const=0;
    virtual pal4::DamageScreenPoint Project(std::uint32_t,const pal4::DamageWorldPoint&)=0;
    virtual pal4::DamageScreenPoint ConvertCoordinates(const pal4::DamageScreenPoint&)=0;
};
class IChapterDamageFeedback {
public:
    virtual ~IChapterDamageFeedback()=default;
    virtual void RequireReady() const=0;
    virtual pal4::IActorControlDamageFeedbackRuntime& Runtime()=0;
    virtual void Advance(float)=0;
    // 4414C0: dispatch the live queues of active Scene players with the
    // current world-frame camera identity.
    virtual void RenderScenePlayers(std::uint32_t camera)=0;
    virtual void Clear()=0;
};
}
