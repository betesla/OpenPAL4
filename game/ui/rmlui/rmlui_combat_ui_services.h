#pragma once

#include "../../app/combat/ui_services.h"
#include <functional>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
// All callbacks address the actual UI/event owners and outlive this adapter.
struct RmlCombatUiBindings {
    std::function<void()> bindInput,unbindInput,unbindConsole,bindHints,unbindHints,
        unbindPlayerWriteback,closePages;
    std::function<void(ICombatSystemStartConsoleRuntime&)> bindConsole;
    std::function<void(portable::CombatStartOwner&,portable::PlayerRoster&,
                       portable::PlayerEquipment&,portable::CombatSkillSystemOwner&)> bindPlayerWriteback;
    std::function<std::array<bool,4>()> pageVisibility;
    std::function<std::uint32_t(std::uint32_t)> ensureHint;
    std::function<void(std::uint32_t)> cleanupHint;
    std::function<void(std::uint32_t,std::u32string_view,float,float,float,std::uint8_t)> showHint;
};

class RmlCombatUiServices final : public IChapterCombatUiServices {
    ICombatSystemUiRuntime& runtime_;
    ICombatUiFrameManager& frame_;
    ::ChapterUiFrameManager& manager_;
    RmlCombatUiBindings bindings_;
public:
    RmlCombatUiServices(ICombatSystemUiRuntime& runtime,ICombatUiFrameManager& frame,
                        ::ChapterUiFrameManager& manager,RmlCombatUiBindings bindings)
        :runtime_(runtime),frame_(frame),manager_(manager),bindings_(std::move(bindings)) {
        if(!bindings_.bindInput || !bindings_.unbindInput || !bindings_.bindConsole || !bindings_.unbindConsole ||
           !bindings_.bindHints || !bindings_.unbindHints || !bindings_.bindPlayerWriteback ||
           !bindings_.unbindPlayerWriteback || !bindings_.closePages || !bindings_.pageVisibility ||
           !bindings_.ensureHint || !bindings_.cleanupHint || !bindings_.showHint)
            throw std::invalid_argument("Rml Combat requires complete UI service bindings");
    }
    bool Uses(const ICombatSystemUiRuntime& runtime,const ICombatUiFrameManager& frame)const noexcept override {
        return &runtime==&runtime_ && &frame==&frame_;
    }
    ::ChapterUiFrameManager* LegacyFrameManager() noexcept override {return &manager_;}
    void BindInput() override {bindings_.bindInput();}
    void UnbindInput() override {bindings_.unbindInput();}
    void BindConsole(ICombatSystemStartConsoleRuntime& console) override {bindings_.bindConsole(console);}
    void UnbindConsole() noexcept override {bindings_.unbindConsole();}
    void BindHints() override {bindings_.bindHints();}
    void UnbindHints() noexcept override {bindings_.unbindHints();}
    ::ChapterCombatHints* Hints() noexcept override {return nullptr;}
    std::uint32_t EnsureHint(std::uint32_t variant) override {return bindings_.ensureHint(variant);}
    void CleanupHint(std::uint32_t hint) override {bindings_.cleanupHint(hint);}
    void ShowHint(std::uint32_t hint,std::u32string_view text,float x,float y,float seconds,std::uint8_t flag) override {
        bindings_.showHint(hint,text,x,y,seconds,flag);
    }
    void BindPlayerWriteback(portable::CombatStartOwner& start,portable::PlayerRoster& party,
        portable::PlayerEquipment& equipment,portable::CombatSkillSystemOwner& skills) override {
        bindings_.bindPlayerWriteback(start,party,equipment,skills);
    }
    void UnbindPlayerWriteback() noexcept override {bindings_.unbindPlayerWriteback();}
    void ClosePages() override {bindings_.closePages();}
    std::array<bool,4> PageVisibility()const override {return bindings_.pageVisibility();}
};
}
