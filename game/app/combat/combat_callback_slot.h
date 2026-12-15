#pragma once
#include "core/combat/combat_system_start_render.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/system_owner.h"
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
class CombatCallbackSlot : public ICombatSystemStartRenderRuntime, public portable::ICombatPointerCommandDispatchHook {
public:
    CombatCallbackSlot(portable::ChapterCombatSystemOwner& system, portable::ICombatPointerCommandDispatchHook& pointer)
        : system_(system), pointer_(pointer) {
        if (!pointer_.Available() || pointer_.Installed())
            throw std::invalid_argument("Combat callback slot requires an available unbound pointer hook");
    }
    CombatCallbackSlot(const CombatCallbackSlot&) = delete;
    CombatCallbackSlot& operator=(const CombatCallbackSlot&) = delete;
    ~CombatCallbackSlot() override {
        if (dispatching_ || combat_ || scene_ || current_) std::terminate();
        if (pointer_.Installed()) pointer_.Uninstall();
    }
    bool Uses(const portable::ChapterCombatSystemOwner& system) const noexcept { return &system_ == &system; }
    std::uint32_t RegisterScene(Callback callback) {
        if (dispatching_ || scene_ || current_ || !callback || !next_scene_ || next_scene_ == CombatSystemStartRender::kRenderCallback)
            throw std::logic_error("Scene callback cannot be registered");
        EnsurePointer(); scene_ = std::move(callback); scene_token_ = next_scene_++; current_ = scene_token_; return scene_token_;
    }
    void UnregisterScene(std::uint32_t token) {
        if (dispatching_ || !scene_ || token != scene_token_ || current_ != token || combat_)
            throw std::logic_error("Scene callback is still borrowed or foreign");
        current_ = scene_token_ = 0; scene_ = {}; if (pointer_.Installed()) pointer_.Uninstall();
    }
    std::uint32_t DispatchRay(const portable::CombatPointerRayInput& input) {
        if (dispatching_) throw std::logic_error("Combat callback dispatch reentered");
        if (!current_) return 2u;
        const Callback* selected{};
        if (current_ == scene_token_ && scene_) selected = &scene_;
        else if (current_ == CombatSystemStartRender::kRenderCallback && combat_) selected = &combat_;
        else throw std::logic_error("Combat callback has no live consumer");
        dispatching_ = true; struct Guard { bool& value; ~Guard() { value = false; } } guard{dispatching_};
        return (*selected)(input);
    }
    bool Available() const noexcept override { return pointer_.Available(); }
    void Install(Callback callback) override {
        if (dispatching_ || combat_ || !callback || current_ != CombatSystemStartRender::kRenderCallback)
            throw std::logic_error("Combat callback cannot be installed");
        EnsurePointer(); combat_ = std::move(callback);
    }
    bool Installed() const noexcept override { return bool(combat_) && pointer_.Installed(); }
    void Uninstall() override {
        if (dispatching_ || !combat_) throw std::logic_error("Combat callback cannot be uninstalled");
        combat_ = {}; if (!scene_ && pointer_.Installed()) pointer_.Uninstall();
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        if (address != system_.Token() + 428u || value != current_) throw std::invalid_argument("Combat saved callback identity");
        system_.WriteWord(address, value);
    }
    std::uint32_t GetRenderCallback() override { return current_; }
    void SetRenderCallback(std::uint32_t value) override {
        if (dispatching_ || (value != 0u && value != CombatSystemStartRender::kRenderCallback && (!scene_ || value != scene_token_)))
            throw std::invalid_argument("Combat callback is unregistered or dispatching");
        current_ = value;
    }
private:
    void EnsurePointer() { if (!pointer_.Installed()) pointer_.Install([this](const auto& input) { return DispatchRay(input); }); }
    portable::ChapterCombatSystemOwner& system_;
    portable::ICombatPointerCommandDispatchHook& pointer_;
    Callback scene_, combat_;
    std::uint32_t current_{}, scene_token_{}, next_scene_{1};
    bool dispatching_{};
};
}
