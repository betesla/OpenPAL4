#include "core/characters/controller.h"
#include "core/characters/pal_actor_control_dispatch.h"
#include "core/characters/pal_actor_control_invincibility.h"
#include "core/characters/pal_actor_control_frame.h"
#include "core/characters/pal_actor_control_status_lifecycle.h"
#include "core/characters/pal_actor_control_status_mode.h"
#include "core/characters/pal_actor_control_player_status.h"
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
bool ActorController::SelectOriginalDispatch(float elapsed,std::uint32_t camera,pal4::IActorControlDispatchRuntime& runtime) {
    if(!Initialized())throw std::logic_error("dispatch before controller initialization");
    return pal4::PalActorControlDispatch::Select(*original_,elapsed,original_->words[1],camera,runtime);
}
std::uint32_t ActorController::EnableOriginalInvincibility(float seconds,pal4::IActorControlInvincibilityRuntime& runtime) {
    if(!Initialized())throw std::logic_error("invincibility before controller initialization");
    return pal4::PalActorControlInvincibility::Enable(*original_,std::bit_cast<std::uint32_t>(seconds),runtime);
}
void ActorController::AdvanceOriginalFrame(float elapsed,pal4::IPalActorControlFrameRuntime& runtime) {
    if(!Initialized())throw std::logic_error("frame before controller initialization");
    pal4::PalActorControlFrame::Update(*original_,elapsed,runtime);
}
void ActorController::AdvanceOriginalStatus(float elapsed,pal4::IActorControlStatusLifecycleRuntime& runtime) {
    if(!Initialized())throw std::logic_error("status before controller initialization");
    if(!std::isfinite(elapsed) || elapsed<0)throw std::invalid_argument("invalid controller status elapsed");
    (void)pal4::PalActorControlStatusLifecycle::Tick(*original_,elapsed,runtime);
}
void ActorController::StartOriginalTimedDamage(float duration,float interval,float percentage,pal4::IActorControlPlayerStatusRuntime& runtime) {
    if(!Initialized())throw std::logic_error("status damage before controller initialization");
    (void)pal4::PalActorControlPlayerStatus::Start(*original_,std::bit_cast<std::uint32_t>(duration),std::bit_cast<std::uint32_t>(interval),percentage,runtime);
}
void ActorController::BeginOriginalMovementStatus(float seconds,pal4::IActorControlStatusLifecycleRuntime& runtime) {
    if(!Initialized())throw std::logic_error("status before controller initialization");
    if(!std::isfinite(seconds) || seconds<0)throw std::invalid_argument("invalid controller status duration");
    pal4::PalActorControlStatusLifecycle::BeginMovement(*original_,std::bit_cast<std::uint32_t>(seconds),runtime);
}
void ActorController::ClearOriginalStatus(pal4::IActorControlStatusLifecycleRuntime& runtime) {
    if(!Initialized())throw std::logic_error("status before controller initialization");
    (void)pal4::PalActorControlStatusLifecycle::Clear(*original_,runtime);
}
bool ActorController::PollOriginalStatusMode(pal4::IActorControlStatusModeRuntime& runtime) {
    if(!Initialized())throw std::logic_error("status mode before controller initialization");
    return pal4::PalActorControlStatusMode::Poll(*original_,runtime)!=0;
}
std::uint32_t ActorController::ActivateOriginalStatusMode(std::uint32_t mode,pal4::IActorControlStatusModeRuntime& runtime) {
    if(!Initialized())throw std::logic_error("status mode before controller initialization");
    return pal4::PalActorControlStatusMode::Activate(*original_,0,mode,runtime);
}
}
