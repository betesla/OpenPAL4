#pragma once
#include "core/combat/combat_roster.h"
#include "core/scripting/native_script_event_router.h"
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace pal4::portable {
// The scene subscriber and model owner must outlive this owner.
class ICombatStageServices {
public:
    virtual ~ICombatStageServices()=default;
    // Token of the real mode-3 me_join_scene subscription on this router.
    virtual std::uint32_t SceneJoinSubscription() const=0;
    virtual std::uint32_t PlayerSceneJoinSubscription() const=0;
};
class CombatStageEntry final {
public:
    CombatStageEntry(CombatRoster&,pal4::NativeScriptEventRouter&,ICombatStageServices&);
    CombatStageEntry(CombatRoster&,pal4::NativeScriptEventRouter&);
    ~CombatStageEntry();
    CombatStageEntry(const CombatStageEntry&)=delete;
    CombatStageEntry& operator=(const CombatStageEntry&)=delete;
    // Actor IDs come from the roster's shared CombatActorRegistry.
    void Join(std::uint32_t actor);
    void LeaveMonster(std::uint32_t actor);
    void JoinPlayer(std::uint32_t actor);
    void LeavePlayer(std::uint32_t actor);
    [[nodiscard]] const std::vector<std::uint32_t>& Stage() const noexcept;
    [[nodiscard]] const std::vector<std::uint32_t>& PlayerStage() const noexcept;
    // Original first monster roster, including actors not currently staged.
    [[nodiscard]] std::vector<std::uint32_t> FirstMonsters() const;
    [[nodiscard]] std::vector<std::uint32_t> FirstPlayers() const;
    void VisitPlayers(const std::function<void(std::uint32_t)>& visitor);
    void VisitMonsters(const std::function<void(std::uint32_t)>& visitor);
    void Close();
    [[nodiscard]] bool HasWorld() const noexcept{return services_!=nullptr;}
private:
    CombatStageEntry(CombatRoster&,pal4::NativeScriptEventRouter&,ICombatStageServices*);
    friend class CombatActorStart;
    friend class CombatSystemManagerEvents;
    CombatMonsterModel& Resolve(std::uint32_t actor) const;
    CombatPlayerModel& ResolvePlayer(std::uint32_t actor) const;
    CombatRoster& roster_;
    pal4::NativeScriptEventRouter& router_;
    ICombatStageServices* services_{};
    std::vector<std::uint32_t> stage_;
    std::vector<CombatActorRegistry::Lease> stage_leases_;
    std::vector<std::uint32_t> player_stage_;
    std::vector<CombatActorRegistry::Lease> player_stage_leases_;
    std::array<std::uint32_t,6> subscriptions_{};
    void Unsubscribe() noexcept;
    bool busy_{},visiting_{},closed_{};
};
}
