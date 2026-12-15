#pragma once
#include "core/combat/combat_miss_actions.h"
#include "core/combat/combat_message_action_owner.h"
#include <functional>
#include <memory>
namespace pal4::portable {
class CombatActorRegistry;class ChapterCombatSystemOwner;class CombatSkillSystemOwner;
class CombatPhysicalServices;class EffectPlayback;

// Shares the physical owner's actual effect-message domain. Dependencies and
// motion callback outlive this service; retire all reaction tasks first.
class CombatFendOffServices final : public ICombatFendOffServices,
                                     public ICombatMessageActionServices {
public:
    CombatFendOffServices(CombatActorRegistry&,ChapterCombatSystemOwner&,
        CombatSkillSystemOwner&,CombatPhysicalServices&,EffectPlayback&,float&,
        std::function<void(std::uint32_t,std::uint32_t)> refresh_motion);
    ~CombatFendOffServices() override;
    CombatFendOffServices(const CombatFendOffServices&)=delete;
    CombatFendOffServices& operator=(const CombatFendOffServices&)=delete;
    void SyncAttachments();
    void RefreshMotion(std::uint32_t,std::uint32_t) override;
    ICombatMessageActionServices& MessageServices(std::uint32_t) override;
    ActorPlayback& Playback(std::uint32_t) override;
    ActorPlayback* AnimationPlayback(std::uint32_t) override;
    void BeginEffects(std::uint32_t) override;
    void ReleaseEffects(std::uint32_t) override;
    bool OwnsEffectEvent(std::uint32_t) const override;
    std::uint8_t PlayAction(std::uint32_t,std::uint32_t,std::string_view) override;
    bool AnimationComplete(std::uint32_t,std::uint32_t,std::string_view) override;
    bool EffectSlotActive(std::uint32_t) override;
    void HandleEffectEvent(std::uint32_t,std::uint32_t,bool) override;
    std::uint32_t ProcessCommand(std::uint32_t,std::string_view) override;
    std::uint32_t ProcessEffectMessage(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
