#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include "combat_actor_visual_services.h"
class ChapterUiSession;
namespace pal4 {class NativeScriptEventRouter;class IAnimationEventQueueActivityRuntime;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class ChapterCombatStatsActors;class CombatMonsterStateEvents;class CombatPlayerStateEvents;
class CombatStartOwner;class CombatCameraProvider;class RenderDevice;
}
namespace pal4::sdl_game {class ICombatActorOverlay;}
// Owns actor UI queues, original activity callbacks and typed event subscriptions.
class ChapterCombatActorVisualEvents final : public pal4::sdl_game::ICombatActorVisualServices {
public:
    using UiTransform=std::function<std::array<float,2>(const std::array<float,2>&)>;
    ChapterCombatActorVisualEvents(pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatStartOwner&,pal4::portable::ChapterCombatStatsActors&,
        pal4::portable::CombatMonsterStateEvents&,pal4::NativeScriptEventRouter&,
        pal4::portable::CombatCameraProvider&,pal4::portable::RenderDevice&,
        ChapterUiSession&,UiTransform,bool subscribe_events=true);
    ChapterCombatActorVisualEvents(pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatStartOwner&,pal4::portable::CombatMonsterStateEvents&,
        pal4::NativeScriptEventRouter&,pal4::portable::CombatCameraProvider&,
        pal4::portable::RenderDevice&,ChapterUiSession&,UiTransform);
    ChapterCombatActorVisualEvents(pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatStartOwner&,pal4::portable::ChapterCombatStatsActors*,
        pal4::portable::CombatMonsterStateEvents&,pal4::NativeScriptEventRouter&,
        pal4::portable::CombatCameraProvider&,pal4::portable::RenderDevice&,
        std::unique_ptr<pal4::sdl_game::ICombatActorOverlay>,UiTransform,bool subscribe_events);
    ~ChapterCombatActorVisualEvents();
    ChapterCombatActorVisualEvents(const ChapterCombatActorVisualEvents&)=delete;
    ChapterCombatActorVisualEvents& operator=(const ChapterCombatActorVisualEvents&)=delete;
    void SynchronizeRoster() override;
    std::size_t ActivityCount(std::uint32_t actor) const;
    void BindStats(pal4::portable::ChapterCombatStatsActors&) override;
    void UnbindStats(pal4::portable::ChapterCombatStatsActors&) override;
    void BindPlayerEvents(pal4::portable::CombatPlayerStateEvents&) override;
    void Update(float);
    void UpdatePlayers(float) override;
    void UpdateMonsters(float) override;
    void Render() override;
    pal4::IAnimationEventQueueActivityRuntime& Activities() override;
    void DispatchConsole(std::uint32_t callback,std::uint32_t payload) override;
    void ShowImmunity(std::uint32_t actor) override;
    void UnsubscribeEvents();
    void Close() override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
