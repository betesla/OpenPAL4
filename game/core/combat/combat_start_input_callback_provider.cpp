#include "core/combat/combat_start_input_callback_provider.h"

#include <exception>
#include <stdexcept>
#include <string>

namespace pal4::portable {

CombatTargetHoverInputOwner::CombatTargetHoverInputOwner(
    CombatTargetInputOwner& target,
    pal4::ICombatSystemStartRenderRuntime& render_callback)
    : target_(target), render_callback_(render_callback) {}

CombatTargetHoverInputOwner::~CombatTargetHoverInputOwner() {
    try {
        Close();
    } catch (...) {
        std::terminate();
    }
}

bool CombatTargetHoverInputOwner::Available() const noexcept {
    return !closed_;
}

void CombatTargetHoverInputOwner::Install() {
    if (!Available() || target_.Installed())
        throw std::logic_error("Combat target hover callback is unavailable");
    target_.Install(render_callback_);
    if (!target_.Installed())
        throw std::logic_error("CombatTargetInputOwner did not install its render callback");
}

bool CombatTargetHoverInputOwner::Installed() const noexcept {
    return !closed_ && target_.Installed();
}

void CombatTargetHoverInputOwner::Close() {
    if (closed_) return;
    if (target_.Installed()) target_.Close();
    if (target_.Installed())
        throw std::logic_error("CombatTargetInputOwner retained its render callback");
    closed_ = true;
}

std::uint32_t CombatTargetHoverInputOwner::DispatchHover(
    const CombatPointerRayInput& input) {
    if (!Installed())
        throw std::logic_error("Combat target hover input is not installed");
    return target_.DispatchHover(input.normalized_screen, input.ray_start,
                                 input.ray_end);
}

CombatStartInputCallbackProvider::CombatStartInputCallbackProvider(
    ICombatStartHoverInputOwner& hover,
    ICombatPointerCommandDispatchHook& hook)
    : hover_(hover), hook_(hook) {}

CombatStartInputCallbackProvider::~CombatStartInputCallbackProvider() {
    try {
        Close();
    } catch (...) {
        std::terminate();
    }
}

bool CombatStartInputCallbackProvider::Available() const noexcept {
    return !closed_ && !installing_ && hover_.Available() && hook_.Available();
}

bool CombatStartInputCallbackProvider::Installed() const noexcept {
    return !closed_ && installed_ && hover_.Installed() && hook_.Installed();
}

void CombatStartInputCallbackProvider::Install() {
    if (!Available() || installed_ || hover_.Installed() || hook_.Installed())
        throw std::logic_error("Combat start input callback has no live platform dispatch hook");

    installing_ = true;
    try {
        hover_.Install();
        if (!hover_.Installed())
            throw std::logic_error("Combat hover callback did not install");
        hook_.Install([this](const CombatPointerRayInput& input) {
            return Dispatch(input);
        });
        if (!hook_.Installed())
            throw std::logic_error("platform did not publish the Combat pointer dispatch hook");
        installed_ = true;
        installing_ = false;
    } catch (...) {
        const auto failure = std::current_exception();
        installing_ = false;
        closed_ = true;
        try {
            RollbackInstall();
        } catch (...) {
            std::throw_with_nested(std::runtime_error(
                "Combat input callback install failed and rollback was incomplete"));
        }
        std::rethrow_exception(failure);
    }
}

std::uint32_t CombatStartInputCallbackProvider::Dispatch(
    const CombatPointerRayInput& input) {
    if (!Installed() || installing_ || dispatching_)
        throw std::logic_error("Combat pointer dispatch is outside its installed input owner");
    dispatching_ = true;
    try {
        const auto result = hover_.DispatchHover(input);
        dispatching_ = false;
        return result;
    } catch (...) {
        dispatching_ = false;
        throw;
    }
}

void CombatStartInputCallbackProvider::RollbackInstall() {
    if (hook_.Installed()) hook_.Uninstall();
    if (hook_.Installed())
        throw std::logic_error("platform retained Combat pointer dispatch after uninstall");
    if (hover_.Installed()) hover_.Close();
    if (hover_.Installed())
        throw std::logic_error("Combat hover callback remained installed after rollback");
    installed_ = false;
}

void CombatStartInputCallbackProvider::Close() {
    if (installing_ || dispatching_)
        throw std::logic_error("Combat input callback cannot close during install or dispatch");
    if (closed_ && !hook_.Installed() && !hover_.Installed()) return;

    if (hook_.Installed()) hook_.Uninstall();
    if (hook_.Installed())
        throw std::logic_error("platform retained Combat pointer dispatch after close");
    if (hover_.Installed()) hover_.Close();
    if (hover_.Installed())
        throw std::logic_error("Combat hover render callback remained installed after close");
    installed_ = false;
    closed_ = true;
}

}  // namespace pal4::portable
