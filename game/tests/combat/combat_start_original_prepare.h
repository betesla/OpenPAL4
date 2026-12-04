#pragma once
#include "core/combat/combat_start_ready_owner.h"
#include <memory>
namespace pal4 {class NativeScriptEventRouter;class RandomNumberGenerator;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class CombatStartOwner;
class EffectPlayback;class GameplayCrtRandom;class CombatFormulaCatalog;class CombatPreparePlaybackServices;
// Deferred only until StartOwner publishes its live SystemManager.
class CombatStartOriginalPrepare final:public ICombatPreparePayloadOwner {
public:
    CombatStartOriginalPrepare(ChapterCombatSystemOwner&,CombatActorManagerIdentity&,EffectPlayback&,
        GameplayCrtRandom&,const CombatFormulaCatalog&,RandomNumberGenerator&,NativeScriptEventRouter&);
    ~CombatStartOriginalPrepare() override;
    void BindStart(CombatStartOwner&);
    void Close();
    [[nodiscard]] NativeScriptEventRouter& Router() noexcept override;
    [[nodiscard]] std::uint32_t Subscription() const noexcept override;
    [[nodiscard]] std::uint32_t Publish(std::int32_t) override;
    void Release(std::uint32_t) override;
    [[nodiscard]] CombatPreparePlaybackServices& Playback();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
