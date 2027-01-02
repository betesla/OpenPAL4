#include "core/combat/combat_start_owner.h"

#include "core/combat/runtime.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_player_equipment.h"
#include "core/inventory/equipment_inventory.h"

#include <stdexcept>
#include <exception>
#include <iostream>
#include <utility>

namespace pal4::portable {

CombatStartOwner::CombatStartOwner(
    ChapterCombatRuntime& request, ICombatSystemStartServices& platform,
    const OriginalCombatData& original, PlayerRoster& players,
    std::span<const EquipmentInstance> inventory,
    std::array<CombatRoster::PlayerBinding, 4> bindings,
    CombatActorRenderBindingFactory render_bindings,
    ICombatModelLifecycle& model_lifecycle,
    ICombatWorldModelServices& world_models,
    ICombatWorldSceneRenderOwner& world_renderer,
    pal4::NativeScriptEventRouter& router,
    ICombatSchedulingContext& scheduling,
    ICombatActorStartServicesFactory& actor_start_factory,
    ChapterCombatSystemOwner* system)
    : platform_(platform), request_config_(request), original_(original),
      players_(players), inventory_(inventory), bindings_(std::move(bindings)),
      render_bindings_(std::move(render_bindings)),
      model_lifecycle_(model_lifecycle), world_models_(world_models),
      world_renderer_(world_renderer),
      router_(router), scheduling_(scheduling),
      actor_start_factory_(actor_start_factory) {
    if (!render_bindings_)
        throw std::invalid_argument("Combat Start owner requires the actual actor render binding factory");
    if (!players_.Prepared())
        throw std::invalid_argument("Combat Start owner requires a prepared original PlayerRoster");
    for (const auto& slot : players_.Slots()) {
        if (!slot.inventory_enabled) continue;
        const auto index = static_cast<std::size_t>(&slot - players_.Slots().data());
        if (!bindings_[index].events || !bindings_[index].activation ||
            slot.role.Text("RA_MODEL").empty())
            throw std::invalid_argument("Combat Start owner requires each active Player's real model and stat owners");
    }
    if (system) manager_events_ = std::make_unique<CombatSystemManagerEvents>(registry_, router_, scheduling_, *system);
    else manager_events_ = std::make_unique<CombatSystemManagerEvents>(registry_, router_, scheduling_);
}

CombatStartOwner::~CombatStartOwner() {
    if (world_lease_ || world_scene_ || stage_ ||
        scheduling_start_ || actor_start_services_ || actor_start_ ||
        (roster_ && (!roster_->Monsters().empty() || !roster_->Players().empty())))
        std::terminate();
}

CombatStartOwner::CombatStartOwner(ChapterCombatRuntime& request,ICombatSystemStartServices& platform,
    const OriginalCombatData& original,PlayerRoster& players,const EquipmentInventory& inventory,
    std::array<CombatRoster::PlayerBinding,4> bindings,CombatActorRenderBindingFactory render_bindings,
    ICombatModelLifecycle& lifecycle,ICombatWorldModelServices& world_models,ICombatWorldSceneRenderOwner& world_renderer,
    pal4::NativeScriptEventRouter& router,ICombatSchedulingContext& scheduling,
    ICombatActorStartServicesFactory& actor_start_factory,ChapterCombatSystemOwner* system)
    :CombatStartOwner(request,platform,original,players,std::span<const EquipmentInstance>{},std::move(bindings),
        std::move(render_bindings),lifecycle,world_models,world_renderer,router,scheduling,actor_start_factory,system){
    live_inventory_=&inventory;
}

void CombatStartOwner::InitializeRequest(std::uint32_t mode) {
    platform_.InitializeRequest(mode);
}
std::int32_t CombatStartOwner::ConfigChildCount(std::uint32_t config) {
    return request_config_.ChildCount(config);
}
std::optional<std::string> CombatStartOwner::FindAttributeString(
    std::uint32_t config, std::string_view key) {
    return request_config_.FindAttributeString(config, key);
}
std::int32_t CombatStartOwner::GetConfigInt(
    std::uint32_t config, std::string_view key, std::int32_t fallback) {
    return request_config_.GetConfigInt(config, key, fallback);
}
bool CombatStartOwner::ColdInitialized() { return platform_.ColdInitialized(); }
void CombatStartOwner::InitializeCold() { platform_.InitializeCold(); }
void CombatStartOwner::ResetCollections() {
    platform_.ResetCollections();
    collections_reset_ = true;
}
void CombatStartOwner::ClearRosters() {
    if (world_lease_ || world_scene_ || stage_ || scheduling_start_ ||
        actor_start_services_ || actor_start_ ||
        (roster_ && (!roster_->Monsters().empty() || !roster_->Players().empty()))) {
        if (!collections_reset_)
            throw std::logic_error("Combat roster retirement must follow the original collection reset");
        RetireAfterLeave();
    }
    platform_.ClearRosters();
    collections_reset_ = false;
}
void CombatStartOwner::ResetConsole() { platform_.ResetConsole(); }
bool CombatStartOwner::Inactive() { return platform_.Inactive(); }
void CombatStartOwner::BindHandModels(CombatPlayerHandModels& models){
    if(hand_models_ || world_lease_ || models.HasSource())throw std::logic_error("Combat hand model owner already bound");
    hand_models_=&models;
}
void CombatStartOwner::UnbindHandModels(CombatPlayerHandModels& models){
    if(hand_models_!=&models || world_lease_ || models.HasSource())throw std::logic_error("Combat hand model owner is still in use");
    hand_models_=nullptr;
}
void CombatStartOwner::BindWorldResources(const CombatWorldResources::Lease& lease) {
    if (!lease || world_lease_ || world_scene_ || stage_ ||
        actor_start_services_ || actor_start_)
        throw std::logic_error("Combat Start world lease cannot be rebound while active");
    auto source = lease.Source();
    if (source_ && source_ != source)
        throw std::logic_error("Combat Start world lease changed its original resource source");
    if (!model_pool_) {
        model_pool_ = std::make_unique<CombatModelPool>(source, model_lifecycle_, render_bindings_);
    }
    if(!roster_)roster_=std::make_unique<CombatRoster>(original_,registry_,*model_pool_);
    if(hand_models_)hand_models_->BindSource(source);
    source_ = std::move(source);
    world_lease_ = &lease;
}
void CombatStartOwner::ClearWorldResources() {
    if (!world_lease_) return;
    if (world_scene_ || stage_ || scheduling_start_ ||
        actor_start_services_ || actor_start_ ||
        !roster_ || !roster_->Monsters().empty() || !roster_->Players().empty() ||
        model_pool_->CachedCount())
        throw std::logic_error("Combat Start owners still borrow the loaded world");
    if(hand_models_)hand_models_->UnbindSource();
    world_lease_ = nullptr;
}
void CombatStartOwner::LoadWorld(std::string_view scene, std::string_view area) {
    if (world_scene_ || stage_ || actor_start_services_ || actor_start_)
        throw std::logic_error("Combat Start world owners are still active");
    if (!world_lease_ || !source_ || !roster_ || world_lease_->Area() != area)
        throw std::logic_error("Combat Start requires the matching loaded CombatWorld area lease");
    platform_.LoadWorld(scene, area);
    // The renderer commits only on success. Until then the local scene owns
    // its subscriptions and closes them before the caller returns the lease.
    auto candidate = std::make_unique<CombatWorldScene>(
        source_, std::string(area), world_lease_->World(), registry_, router_, world_models_);
    candidate->BindRoster(*roster_);
    world_renderer_.PrepareWorld(*candidate);
    world_scene_ = std::move(candidate);
}
void CombatStartOwner::InitializeGameManager() {
    if (!world_scene_ || !roster_ || !manager_events_ || stage_ ||
        actor_start_services_ || actor_start_)
        throw std::logic_error("Combat game manager requires a newly loaded CombatWorld");
    platform_.InitializeGameManager();

    InitializeActorStage(std::make_unique<CombatStageEntry>(*roster_,router_,*world_scene_));
}
void CombatStartOwner::InitializeActorStage(std::unique_ptr<CombatStageEntry> stage) {
    manager_events_->BindStage(*stage);
    std::unique_ptr<ICombatActorStartServices> actor_services;
    std::unique_ptr<CombatSchedulingStartServices> actor_start;
    std::unique_ptr<CombatActorStart> creation;
    try {
        actor_services = actor_start_factory_.Create(registry_, router_, *manager_events_, scheduling_);
        if (!actor_services) throw std::logic_error("Combat actor-start factory returned no real services");
        actor_start = std::make_unique<CombatSchedulingStartServices>(*manager_events_, *actor_services);
        if(live_inventory_)
            creation = std::make_unique<CombatActorStart>(*roster_, registry_, *stage, router_, request_config_, players_, *live_inventory_, bindings_, *actor_start);
        else
            creation = std::make_unique<CombatActorStart>(*roster_, registry_, *stage, router_, request_config_, players_, inventory_, bindings_, *actor_start);
    } catch (...) {
        manager_events_->UnbindStage(*stage);
        throw;
    }
    stage_ = std::move(stage);
    actor_start_services_ = std::move(actor_services);
    scheduling_start_ = std::move(actor_start);
    actor_start_ = std::move(creation);
}
void CombatStartOwner::BindPreActorUi(std::function<void()> bind,std::function<void()> rollback){
    if(pre_actor_ui_ || !bind || !rollback)throw std::logic_error("invalid Combat pre-actor UI binding");
    pre_actor_ui_=std::move(bind);pre_actor_ui_rollback_=std::move(rollback);
}
void CombatStartOwner::UnbindPreActorUi(){pre_actor_ui_={};pre_actor_ui_rollback_={};}
void CombatStartOwner::ShowUi() {
    if(Inactive()){
        if(world_lease_ || world_scene_ || stage_ || actor_start_services_ || actor_start_)
            throw std::logic_error("Quick Combat requires an idle model-free actor graph");
        roster_=std::make_unique<CombatRoster>(original_,registry_);
        InitializeActorStage(std::make_unique<CombatStageEntry>(*roster_,router_));
    }
    platform_.ShowUi();
    if(pre_actor_ui_)pre_actor_ui_();
}
void CombatStartOwner::RequireCreationOwner() const {
    if (!roster_ || !manager_events_ || !stage_ || !scheduling_start_ || !actor_start_services_ || !actor_start_ ||
        stage_->HasWorld()!=bool(world_scene_) || roster_->HasModelPool()!=bool(world_scene_))
        throw std::logic_error("Combat actor creation requires matching roster, manager, stage, and actor-entry owners");
}
void CombatStartOwner::CreateSummonedMonster(std::int32_t id) {
    if(!actor_start_)throw std::logic_error("Combat summon actor owner is unavailable");
    actor_start_->CreateSummonedMonster(id);
}
void CombatStartOwner::CreateMonsters(std::uint32_t config, std::int32_t count) {
    RequireCreationOwner();
    try{actor_start_->CreateMonsters(config, count);}catch(...){
        const auto failure=std::current_exception();
        try{if(pre_actor_ui_rollback_)pre_actor_ui_rollback_();}
        catch(const std::exception& error){std::clog<<"Combat pre-actor UI rollback failed: "<<error.what()<<std::endl;}
        catch(...){std::clog<<"Combat pre-actor UI rollback failed with a non-standard exception"<<std::endl;}
        std::rethrow_exception(failure);
    }
}
void CombatStartOwner::CreatePlayers() {
    RequireCreationOwner();
    try{actor_start_->CreatePlayers();}catch(...){
        const auto failure=std::current_exception();
        try{if(pre_actor_ui_rollback_)pre_actor_ui_rollback_();}
        catch(const std::exception& error){std::clog<<"Combat pre-actor UI rollback failed: "<<error.what()<<std::endl;}
        catch(...){std::clog<<"Combat pre-actor UI rollback failed with a non-standard exception"<<std::endl;}
        std::rethrow_exception(failure);
    }
}
bool CombatStartOwner::HasPlayers() {
    RequireCreationOwner();
    return actor_start_->HasPlayers();
}
bool CombatStartOwner::CommitReady(std::int32_t start_type) {
    return platform_.CommitReady(start_type);
}

void CombatStartOwner::RetireActorOwners() {
    const bool has_roster = roster_ &&
        (!roster_->Monsters().empty() || !roster_->Players().empty());
    if (!world_scene_ && !stage_ && !scheduling_start_ &&
        !actor_start_services_ && !actor_start_ && !has_roster)
        return;
    if (!stage_) {
        if (has_roster)
            throw std::logic_error("Combat roster has actors without stage and manager owners");
        actor_start_.reset();
        scheduling_start_.reset();
        if (world_scene_) {
            world_scene_->Close();
            world_renderer_.ReleaseWorld(*world_scene_);
        }
        if (roster_) roster_->Clear();
        actor_start_services_.reset();
        if (model_pool_) model_pool_->Clear();
        world_scene_.reset();
        return;
    }
    if (!roster_ || !stage_ || !manager_events_ || !actor_start_services_ ||
        stage_->HasWorld()!=bool(world_scene_) || roster_->HasModelPool()!=bool(world_scene_))
        throw std::logic_error("Combat actor owner graph is incomplete during retirement");
    if (!stage_->Stage().empty() || !stage_->PlayerStage().empty())
        throw std::logic_error("Combat stage actors must leave before model retirement");
    if (manager_events_->Count() != 0u)
        throw std::logic_error("Combat scheduled actions must retire before actor models");

    actor_start_factory_.PrepareRetirement();
    for (const auto& monster : roster_->Monsters()) {
        const auto actor = registry_.Find(*monster);
        if (!actor) throw std::logic_error("Combat monster lost its registry identity");
        const auto expected = (world_scene_ && monster->ModelBinding().OwnsChild() ? 1u : 0u) +
                              (manager_retirement_done_.contains(*actor) ? 0u : 1u) +
                              actor_start_factory_.RetainedActorLeases(*actor);
        if (registry_.BorrowCount(*actor) != expected)
            throw std::logic_error("Combat monster has a foreign owner at retirement");
    }
    for (const auto& player : roster_->Players()) {
        const auto expected = (world_scene_ && player.model->Cache().OwnsLease() ? 1u : 0u) +
                              (manager_retirement_done_.contains(player.actor) ? 0u : 1u) +
                              actor_start_factory_.RetainedActorLeases(player.actor);
        if (registry_.BorrowCount(player.actor) != expected)
            throw std::logic_error("Combat Player has a foreign owner at retirement");
    }

    actor_start_.reset();
    scheduling_start_.reset();
    if(world_scene_){
        world_scene_->Close();
        world_renderer_.ReleaseWorld(*world_scene_);
    }

    for (const auto& monster : roster_->Monsters()) {
        const auto actor = *registry_.Find(*monster);
        if (!actor_retirement_done_.contains(actor)) {
            actor_start_factory_.RetireMonster(*monster, actor);
            actor_retirement_done_.insert(actor);
        }
        if (!manager_retirement_done_.contains(actor)) {
            manager_events_->RetireActor(actor);
            manager_retirement_done_.insert(actor);
        }
    }
    for (const auto& player : roster_->Players()) {
        const auto actor = player.actor;
        if (!actor_retirement_done_.contains(actor)) {
            actor_start_factory_.RetirePlayer(*player.model, actor);
            actor_retirement_done_.insert(actor);
        }
        if (!manager_retirement_done_.contains(actor)) {
            manager_events_->RetireActor(actor);
            manager_retirement_done_.insert(actor);
        }
    }

    manager_events_->UnbindStage(*stage_);
    stage_->Close();
    roster_->Clear();
    actor_start_services_.reset();
    if(world_scene_)model_pool_->Clear();
    world_scene_.reset();
    stage_.reset();
    if(!roster_->HasModelPool())roster_.reset();
    scheduling_start_.reset();
    actor_start_.reset();
    actor_retirement_done_.clear();
    manager_retirement_done_.clear();
}

void CombatStartOwner::RetireAfterLeave() {
    if (retiring_) throw std::logic_error("Combat session retirement reentered");
    struct Guard final {
        bool& value;
        explicit Guard(bool& flag) : value(flag) { value = true; }
        ~Guard() { value = false; }
    } guard(retiring_);
    RetireActorOwners();
}

CombatActorRegistry& CombatStartOwner::Registry() noexcept { return registry_; }
CombatRoster& CombatStartOwner::Roster() {
    if (!roster_) throw std::logic_error("Combat Start owner has no actor roster");
    return *roster_;
}
CombatWorldScene* CombatStartOwner::WorldScene() noexcept { return world_scene_.get(); }
CombatStageEntry* CombatStartOwner::StageEntry() noexcept { return stage_.get(); }
void CombatStartOwner::InitializeReplacement(std::uint32_t actor,std::uint32_t slot) {
    if(!actor_start_ || retiring_)throw std::logic_error("Combat replacement entry is unavailable");
    actor_start_->InitializeReplacement(actor,slot);
}
void CombatStartOwner::BindSubstitution(const void* owner,std::function<bool(std::uint32_t)> handler) {
    if(!owner || !handler || substitution_)throw std::logic_error("Combat substitution already bound or invalid");
    substitution_owner_=owner;substitution_=std::move(handler);
}
void CombatStartOwner::UnbindSubstitution(const void* owner) {
    if(!owner || owner!=substitution_owner_)throw std::invalid_argument("foreign Combat substitution owner");
    substitution_={};substitution_owner_=nullptr;
}
bool CombatStartOwner::Substitute(std::uint32_t actor) {
    if(!substitution_)throw std::logic_error("Combat substitution owner is not bound");
    return substitution_(actor);
}
CombatSystemManagerEvents& CombatStartOwner::ManagerEvents() {
    if (!manager_events_) throw std::logic_error("Combat manager event owner is not initialized");
    return *manager_events_;
}

} // namespace pal4::portable
