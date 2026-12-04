#include "core/combat/combat_start_ready_owner.h"

#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_ready_formation.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_system_manager_events.h"

#include <algorithm>
#include <array>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
// 5756D0 initializes the request with phase 7 before creating the roster.
constexpr std::uint32_t kPreCommitPhase = 7u;
}


CombatStartReadyOwner::CombatStartReadyOwner(
    pal4::ICombatSystemStartServices& platform,
    CombatSystemFrameState& frame_state,
    pal4::NativeScriptEventRouter& router,
    ICombatStartInputCallback& input,
    ICombatPreparePayloadOwner& prepare_payload,
    ICombatStartSpatialListener& listener)
    : platform_(platform), frame_state_(frame_state), router_(router),
      input_(input), prepare_payload_(prepare_payload), listener_(listener) {
    if (&prepare_payload_.Router() != &router_)
        throw std::invalid_argument("Combat prepare payload uses another script router");
}

CombatStartReadyOwner::~CombatStartReadyOwner() = default;

void CombatStartReadyOwner::BindStartOwner(CombatStartOwner& owner) {
    if (start_ || frame_state_.phase != kPreCommitPhase)
        throw std::logic_error("Combat ready owner cannot rebind after commit");
    start_ = &owner;
}

void CombatStartReadyOwner::InitializeRequest(std::uint32_t mode) {
    platform_.InitializeRequest(mode);
}
std::int32_t CombatStartReadyOwner::ConfigChildCount(std::uint32_t config) {
    return platform_.ConfigChildCount(config);
}
std::optional<std::string> CombatStartReadyOwner::FindAttributeString(
    std::uint32_t config, std::string_view key) {
    return platform_.FindAttributeString(config, key);
}
std::int32_t CombatStartReadyOwner::GetConfigInt(
    std::uint32_t config, std::string_view key, std::int32_t fallback) {
    return platform_.GetConfigInt(config, key, fallback);
}
bool CombatStartReadyOwner::ColdInitialized() {
    return platform_.ColdInitialized();
}
void CombatStartReadyOwner::InitializeCold() { platform_.InitializeCold(); }
void CombatStartReadyOwner::ResetCollections() { platform_.ResetCollections(); }
void CombatStartReadyOwner::ClearRosters() { platform_.ClearRosters(); }
void CombatStartReadyOwner::ResetConsole() { platform_.ResetConsole(); }
bool CombatStartReadyOwner::Inactive() { return platform_.Inactive(); }
void CombatStartReadyOwner::LoadWorld(std::string_view scene,
                                     std::string_view area) {
    platform_.LoadWorld(scene, area);
}
void CombatStartReadyOwner::InitializeGameManager() {
    platform_.InitializeGameManager();
}
void CombatStartReadyOwner::ShowUi() { platform_.ShowUi(); }
void CombatStartReadyOwner::CreateMonsters(std::uint32_t config,
                                           std::int32_t count) {
    platform_.CreateMonsters(config, count);
}
void CombatStartReadyOwner::CreatePlayers() { platform_.CreatePlayers(); }

bool CombatStartReadyOwner::HasPlayers() {
    if (!start_) throw std::logic_error("Combat ready owner is not bound to CombatStartOwner");
    auto& roster = start_->Roster();
    if (!roster.HasPlayers()) return false;
    const auto* stage = start_->StageEntry();
    if (!stage) throw std::logic_error("Combat ready gate has no actual stage owner");
    auto& registry = start_->Registry();
    auto& manager = start_->ManagerEvents();
    const auto& player_stage = stage->PlayerStage();
    ValidateCombatReadyFormation(roster,player_stage,registry,[&manager](auto actor){
        static_cast<void>(manager.ActionState(actor));
    });
    ValidateReadyBindings();
    return true;
}

bool CombatStartReadyOwner::CommitReady(std::int32_t start_type) {
    bool rollback_started=false;
    try {
        if(prepare_roster_)prepare_roster_();
        const auto result=pal4::CombatSystemStartReady::Commit(start_type, *this);
        if(!result && rollback_roster_){rollback_started=true;rollback_roster_();}
        return result;
    } catch(...) {
        const auto failure=std::current_exception();
        try { if(!rollback_started && rollback_roster_)rollback_roster_(); }
        catch(const std::exception& error) { std::clog<<"Combat ready rollback failed: "<<error.what()<<std::endl; }
        catch(...) { std::clog<<"Combat ready rollback failed with a non-standard exception"<<std::endl; }
        std::rethrow_exception(failure);
    }
}

void CombatStartReadyOwner::BindStagedRoster(std::function<void()> prepare,std::function<void()> rollback){
    if(prepare_roster_ || !prepare || !rollback)throw std::logic_error("invalid Combat staged roster lifecycle");
    prepare_roster_=std::move(prepare);rollback_roster_=std::move(rollback);
}
void CombatStartReadyOwner::UnbindStagedRoster(){prepare_roster_={};rollback_roster_={};}

void CombatStartReadyOwner::ValidateReadyBindings() const {
    if (!start_) throw std::logic_error("Combat ready owner is not bound to CombatStartOwner");
    if (!input_.Available())
        throw std::logic_error("Combat ready requires a real input callback installer");
    if (!listener_.Available())
        throw std::logic_error("Combat ready requires a selected spatial listener");
    if (&prepare_payload_.Router() != &router_ ||
        !router_.SubscriptionMatches(prepare_payload_.Subscription(),
                                     "combat_prepare", 1u))
        throw std::logic_error("Combat ready requires the actual mode-1 combat_prepare consumer");
}

void CombatStartReadyOwner::InstallInputCallback() {
    ValidateReadyBindings();
    if (input_.Installed())
        throw std::logic_error("Combat input callback is already installed");
    input_.Install();
    if (!input_.Installed())
        throw std::logic_error("Combat input callback installer did not publish a callback");
}

void CombatStartReadyOwner::PublishStateOne() {
    frame_state_.phase = 1u;
}

void CombatStartReadyOwner::DispatchPrepare(std::int32_t start_type) {
    if (frame_state_.phase != 1u)
        throw std::logic_error("combat_prepare requires published frame phase one");
    if (!input_.Installed())
        throw std::logic_error("combat_prepare requires the installed Combat input callback");
    ValidateReadyBindings();
    const auto payload = prepare_payload_.Publish(start_type);
    if (!payload)
        throw std::logic_error("Combat prepare payload owner returned an invalid token");
    try {
        static_cast<void>(router_.Dispatch("combat_prepare", payload));
    } catch (...) {
        const auto failure = std::current_exception();
        try {
            prepare_payload_.Release(payload);
        } catch (...) {
            std::throw_with_nested(std::runtime_error(
                "Combat prepare dispatch failed and its logical payload did not retire"));
        }
        std::rethrow_exception(failure);
    }
    prepare_payload_.Release(payload);
}

void CombatStartReadyOwner::ResetAudioPosition() {
    if (!listener_.Available())
        throw std::logic_error("Combat spatial listener disappeared before ready reset");
    listener_.SetPosition({0.0f, 0.0f, 0.0f});
}

} // namespace pal4::portable
