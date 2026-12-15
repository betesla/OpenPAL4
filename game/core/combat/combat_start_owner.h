#pragma once

#include "core/combat/combat_system_start.h"
#include "core/combat/request_config.h"
#include "core/combat/combat_actor_start.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_roster.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/combat_world_scene.h"
#include "core/combat/combat_world_resources.h"
#include "core/combat/original_combat_data.h"
#include "core/characters/player.h"
#include "core/characters/player_equipment.h"

#include <array>
#include <functional>
#include <memory>
#include <set>
#include <span>

namespace pal4::portable {
class ICombatWorldSceneRenderOwner;
class ChapterCombatSystemOwner;
class EquipmentInventory;
class CombatPlayerHandModels;

// Removes actor-owned stats, event subscriptions, skills and other state while
// the model and registry identity are still valid. Implementations must make
// each operation idempotent so a later operation failure can be retried.
class ICombatStartActorRetirementServices {
public:
    virtual ~ICombatStartActorRetirementServices() = default;
    // Drop cross-actor skill contexts before checking individual identities.
    // This operation must be idempotent and safe to retry after failure.
    virtual void PrepareRetirement() = 0;
    // Number of registry leases owned by this provider for this actor after
    // preparation (or after a previous partial retirement).
    virtual std::size_t RetainedActorLeases(std::uint32_t actor) const = 0;
    virtual void RetireMonster(CombatMonsterModel&, std::uint32_t actor) = 0;
    virtual void RetirePlayer(CombatPlayerModel&, std::uint32_t actor) = 0;
};

// Builds the real stat/skill/alive/start service chain only after the owner
// has created its shared manager and stage. Retirement is the matching tail;
// the returned service chain remains alive through model destruction.
class ICombatActorStartServicesFactory : public ICombatStartActorRetirementServices {
public:
    virtual std::unique_ptr<ICombatActorStartServices> Create(
        CombatActorRegistry&, pal4::NativeScriptEventRouter&,
        CombatSystemManagerEvents&, ICombatSchedulingContext&) = 0;
};

// Borrowed by CombatRuntimeOwner. Called only after the original Leave path
// has returned, before its CombatWorld lease is released.
class ICombatStartSessionLifecycle {
public:
    virtual ~ICombatStartSessionLifecycle() = default;
    virtual void BindWorldResources(const CombatWorldResources::Lease&) = 0;
    virtual void ClearWorldResources() = 0;
    virtual void RetireAfterLeave() = 0;
};

// Production Start provider for the portable Combat model owners. It preserves
// CombatSystemStart's ordering and delegates system/UI/world/ready operations
// to the existing platform owner. Monster and Player creation use the same
// assigned XML, original records, PlayerRoster, actor registry, model pool,
// stage and actor-entry chain used by the rest of portable Combat.
//
// All source, actor, stats, activation and render owners are required borrowed
// dependencies and must outlive this owner. No member pretends that a host
// dependency is ready or succeeds when a real owner is absent.
class CombatStartOwner final : public ICombatSystemStartServices,
                              public ICombatStartSessionLifecycle {
public:
    // Fixture overload: inventory backing storage must remain stable until
    // actor creation completes. Production should use the live owner overload.
    CombatStartOwner(
        ChapterCombatRuntime&, ICombatSystemStartServices& platform,
        const OriginalCombatData&, PlayerRoster&,
        std::span<const EquipmentInstance>,
        std::array<CombatRoster::PlayerBinding, 4>,
        CombatActorRenderBindingFactory,
        ICombatModelLifecycle&,
        ICombatWorldModelServices&, ICombatWorldSceneRenderOwner&,
        pal4::NativeScriptEventRouter&,
        ICombatSchedulingContext&, ICombatActorStartServicesFactory&,
        ChapterCombatSystemOwner* system = nullptr);
    // The inventory owner outlives Start and must not mutate during CreatePlayers.
    CombatStartOwner(
        ChapterCombatRuntime&, ICombatSystemStartServices& platform,
        const OriginalCombatData&, PlayerRoster&, const EquipmentInventory&,
        std::array<CombatRoster::PlayerBinding, 4>, CombatActorRenderBindingFactory,
        ICombatModelLifecycle&, ICombatWorldModelServices&, ICombatWorldSceneRenderOwner&,
        pal4::NativeScriptEventRouter&, ICombatSchedulingContext&,
        ICombatActorStartServicesFactory&, ChapterCombatSystemOwner* system = nullptr);
    ~CombatStartOwner() override;
    CombatStartOwner(const CombatStartOwner&) = delete;
    CombatStartOwner& operator=(const CombatStartOwner&) = delete;

    void InitializeRequest(std::uint32_t) override;
    std::int32_t ConfigChildCount(std::uint32_t) override;
    std::optional<std::string> FindAttributeString(std::uint32_t,
                                                    std::string_view) override;
    std::int32_t GetConfigInt(std::uint32_t, std::string_view,
                              std::int32_t) override;
    bool ColdInitialized() override;
    void InitializeCold() override;
    void ResetCollections() override;
    void ClearRosters() override;
    void ResetConsole() override;
    bool Inactive() override;
    void LoadWorld(std::string_view scene, std::string_view area) override;
    void InitializeGameManager() override;
    void ShowUi() override;
    void CreateMonsters(std::uint32_t config, std::int32_t count) override;
    void CreateSummonedMonster(std::int32_t id);
    void CreatePlayers() override;
    bool HasPlayers() override;
    bool CommitReady(std::int32_t start_type) override;

    void BindWorldResources(const CombatWorldResources::Lease&) override;
    void BindHandModels(CombatPlayerHandModels&);
    void UnbindHandModels(CombatPlayerHandModels&);
    void BindPreActorUi(std::function<void()>,std::function<void()> rollback);
    void UnbindPreActorUi();
    void ClearWorldResources() override;
    void RetireAfterLeave() override;
    [[nodiscard]] CombatActorRegistry& Registry() noexcept;
    [[nodiscard]] bool OwnsPlayers(const PlayerRoster& players) const noexcept { return &players_==&players; }
    [[nodiscard]] const OriginalCombatData& OriginalData() const noexcept { return original_; }
    [[nodiscard]] CombatRoster& Roster();
    [[nodiscard]] CombatWorldScene* WorldScene() noexcept;
    [[nodiscard]] CombatStageEntry* StageEntry() noexcept;
    void InitializeReplacement(std::uint32_t actor,std::uint32_t slot);
    void BindSubstitution(const void* owner,std::function<bool(std::uint32_t)>);
    void UnbindSubstitution(const void* owner);
    bool Substitute(std::uint32_t actor);
    [[nodiscard]] CombatSystemManagerEvents& ManagerEvents();

private:
    void RequireCreationOwner() const;
    void InitializeActorStage(std::unique_ptr<CombatStageEntry>);
    void RetireActorOwners();

    ICombatSystemStartServices& platform_;
    ChapterCombatRequestConfig request_config_;
    const OriginalCombatData& original_;
    PlayerRoster& players_;
    std::span<const EquipmentInstance> inventory_;
    const EquipmentInventory* live_inventory_{};
    std::array<CombatRoster::PlayerBinding, 4> bindings_;
    CombatActorRenderBindingFactory render_bindings_;
    std::shared_ptr<ArenaSource> source_;
    const CombatWorldResources::Lease* world_lease_{};
    CombatPlayerHandModels* hand_models_{};
    std::function<void()> pre_actor_ui_,pre_actor_ui_rollback_;
    const void* substitution_owner_{};
    std::function<bool(std::uint32_t)> substitution_;
    ICombatModelLifecycle& model_lifecycle_;
    ICombatWorldModelServices& world_models_;
    ICombatWorldSceneRenderOwner& world_renderer_;
    pal4::NativeScriptEventRouter& router_;
    ICombatSchedulingContext& scheduling_;
    ICombatActorStartServicesFactory& actor_start_factory_;

    CombatActorRegistry registry_;
    std::unique_ptr<CombatModelPool> model_pool_;
    std::unique_ptr<CombatRoster> roster_;
    std::unique_ptr<CombatWorldScene> world_scene_;
    std::unique_ptr<CombatSystemManagerEvents> manager_events_;
    std::unique_ptr<CombatStageEntry> stage_;
    std::unique_ptr<CombatSchedulingStartServices> scheduling_start_;
    std::unique_ptr<ICombatActorStartServices> actor_start_services_;
    std::unique_ptr<CombatActorStart> actor_start_;
    std::set<std::uint32_t> actor_retirement_done_;
    std::set<std::uint32_t> manager_retirement_done_;
    bool collections_reset_{};
    bool retiring_{};
};

} // namespace pal4::portable
