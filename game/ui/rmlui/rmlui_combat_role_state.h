#pragma once
#include "ui/game/control_page_view.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {class CombatStartOwner;class CombatSkillExecution;class ChapterCombatSystemOwner;class ChapterCombatTimedEvents;class PlayerRoster;class ICombatActorEventDispatcher;}

namespace pal4::sdl_game {

// All borrowed game owners and decoder callbacks must outlive this frame.
class RmlCombatRoleState final {
public:
    using ActorDecoder=std::function<std::uint32_t(std::uint32_t)>;
    using StatDecoder=std::function<std::pair<std::uint32_t,std::uint32_t>(std::uint32_t)>;
    using StatusClick=std::function<void()>;
    RmlCombatRoleState(portable::ControlPageView&,portable::UiReader,std::uint32_t main_console,
        pal4::portable::CombatStartOwner&,pal4::portable::CombatSkillExecution&,
        pal4::portable::ChapterCombatSystemOwner&,pal4::portable::ChapterCombatTimedEvents&,
        pal4::portable::PlayerRoster&,pal4::NativeScriptEventRouter&,
        pal4::portable::ICombatActorEventDispatcher&,ActorDecoder,StatDecoder,StatusClick);
    ~RmlCombatRoleState();
    RmlCombatRoleState(const RmlCombatRoleState&)=delete;
    RmlCombatRoleState& operator=(const RmlCombatRoleState&)=delete;
    void SetVisible(bool,std::uint32_t parent);
    void RefreshActor(std::uint32_t actor);
    void RefreshStatus(std::uint32_t actor);
    void Close();
    bool Pointer(const portable::ControlPointerEvent&);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
