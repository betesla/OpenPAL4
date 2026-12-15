#include "core/session/foundry_state.h"

#include "core/session/game_session.h"
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::uint32_t scene_state = 1, trade_state = 4, foundry_state = 5;

ChapterStateRegistry& FoundryRegistry(ChapterHost& host) {
    if (!host.application_states || !host.game_services)
        throw std::logic_error("Foundry requires an initialized chapter session");
    return host.application_states->CombatComposition().States();
}
}

struct ChapterFoundryStateOwner::Impl final : IChapterState {
    ChapterHost& host;
    ChapterApplicationStates* application;
    GameServices* services;
    ChapterStateRegistry& registry;
    ChapterFoundryPresentation presentation;
    ChapterClock::time_point paused_at;
    float elapsed{};
    bool entered{}, close_requested{}, closed{};

    Impl(ChapterHost& owner, ChapterFoundryPresentation display)
        : host(owner), application(owner.application_states.get()),
          services(owner.game_services.get()), registry(FoundryRegistry(owner)),
          presentation(std::move(display)) {
        if (!presentation.open || !presentation.update || !presentation.draw || !presentation.close)
            throw std::invalid_argument("Foundry requires all presentation callbacks");
    }

    bool Active() const noexcept {
        return !closed && entered && host.application_states.get() == application;
    }

    void ResetInput() {
        host.movement_input_gate.Arm(host.input_x, host.input_y);
        host.input_x = host.input_y = 0;
        host.camera_yaw_input = host.camera_pitch_input = 0;
        host.direction_input.Reset();
        host.confirm_pending = false;
        host.confirm_suppressed = host.input_confirm;
        host.free_control_active = false;
    }

    std::uint32_t Id() const noexcept override { return foundry_state; }

    bool Enter(std::uint32_t previous, std::uint32_t argument) override {
        if (closed || entered || previous != trade_state || argument ||
            host.scene_ui.game_state != scene_state || !host.trade.FoundryActive())
            throw std::logic_error("invalid Foundry state entry");
        try {
            host.console.SetVisibilityWord(0);
            host.scene_ui.OnWorldActorEvent(false);
            host.scene_ui.HideInteraction();
            host.scene_ui.game_state = foundry_state;
            presentation.open();
            ResetInput();
            paused_at = ChapterClock::now();
            elapsed = 0;
            close_requested = false;
            entered = true;
            return true;
        } catch (...) {
            presentation.close();
            host.scene_ui.game_state = scene_state;
            if (host.controller.State().enabled) host.scene_ui.OnWorldActorEvent(true);
            ResetInput();
            throw;
        }
    }

    void Leave(std::uint32_t next) override {
        if (!entered) return;
        presentation.close();
        host.animation_start += ChapterClock::now() - paused_at;
        host.scene_ui.game_state = scene_state;
        if (next == scene_state && host.controller.State().enabled)
            host.scene_ui.OnWorldActorEvent(true);
        ResetInput();
        (void)host.trade.LeaveFoundry();
        entered = false;
        close_requested = false;
    }

    std::uint32_t Update(float step) override {
        if (!Active()) throw std::logic_error("Foundry update requires its active state");
        elapsed = step;
        if (!close_requested) presentation.update(step);
        if (close_requested && !registry.Transition(trade_state, 0))
            throw std::runtime_error("Trade rejected Foundry return");
        return 1;
    }

    void Render(std::uint32_t) override {
        if (!Active()) throw std::logic_error("Foundry render requires its active state");
        presentation.draw(elapsed);
    }
    bool NeedsLeave() const noexcept override { return entered; }
    bool CanRetire() const noexcept override { return !entered; }

    void Close() {
        if (closed) return;
        if (host.application_states.get() != application || host.game_services.get() != services)
            throw std::logic_error("Foundry state must close before StopGame");
        if (registry.CurrentStateIdentity() == this) {
            if (registry.Faulted()) registry.LeaveFaulted(scene_state);
            else if (!registry.Transition(scene_state, 0))
                throw std::runtime_error("Scene rejected Foundry shutdown");
        }
        presentation = {};
        closed = true;
    }
};

ChapterFoundryStateOwner::ChapterFoundryStateOwner(ChapterHost& host, ChapterFoundryPresentation display)
    : impl_(std::make_shared<Impl>(host, std::move(display))) {
    (void)impl_->registry.Register(impl_);
}
ChapterFoundryStateOwner::~ChapterFoundryStateOwner() {
    try { Close(); } catch (...) { std::terminate(); }
}
bool ChapterFoundryStateOwner::OpenFromShop() {
    auto& p = *impl_;
    if (p.closed || p.registry.CurrentStateId() != trade_state ||
        !p.host.trade.EnterFoundry(p.host.game_entries.Get(15).value_or(0) != 0))
        return false;
    try {
        if (!p.registry.Transition(foundry_state, 0)) {
            (void)p.host.trade.LeaveFoundry();
            return false;
        }
    } catch (...) {
        (void)p.host.trade.LeaveFoundry();
        throw;
    }
    return p.Active();
}
void ChapterFoundryStateOwner::RequestClose() noexcept {
    if (Active()) impl_->close_requested = true;
}
bool ChapterFoundryStateOwner::Active() const noexcept { return impl_->Active(); }
void ChapterFoundryStateOwner::Close() { impl_->Close(); }
}
