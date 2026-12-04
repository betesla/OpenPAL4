#pragma once
#include "../../ui/rmlui/rmlui_player_views.h"
#include "core/saves/save_catalog.h"
#include <SDL.h>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::sdl_game {
struct TitleLoadTestObservation {
    bool title_ready{},menu_present{},started{},scene_ready{},runtime_failed{};
    TitleLoadObservation load;
    // Set by the host at the real TakeLoadRequest boundary, before loading.
    std::optional<std::int32_t> dispatched_slot;
    std::string world,scene;
};
// One returned key corresponds to a real queued SDL keydown/up. The host must
// process it before the next Step; the driver never invokes a menu action.
class TitleLoadInputDriver final {
    enum class Phase { title,open,select,confirm,loading,done };
    Phase phase_{Phase::title};std::int32_t first_slot_{-1};
    std::string expected_world_,expected_scene_;
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
public:
    TitleLoadInputDriver(const std::filesystem::path& save_root,std::string world,std::string scene)
        :expected_world_(std::move(world)),expected_scene_(std::move(scene)){
        Check(!expected_world_.empty() && !expected_scene_.empty(),"title load test requires target scene");
        portable::SaveCatalog catalog(save_root);
        for(unsigned page=0;page<portable::SaveCatalog::pages && first_slot_<0;++page)
            for(const auto& item:catalog.ReadPage(page))if(item.header && item.error.empty()){first_slot_=item.slot;break;}
        Check(first_slot_>=0,"title load test requires a readable save");
    }
    std::int32_t ExpectedSlot()const noexcept{return first_slot_;}
    bool Complete()const noexcept{return phase_==Phase::done;}
    std::optional<SDL_Keycode> Step(const TitleLoadTestObservation& live){
        Check(!live.runtime_failed,"title load runtime failure");
        switch(phase_){
        case Phase::title:
            if(!live.title_ready)return {};
            Check(live.menu_present && !live.started && !live.load.visible,"title load expected initial menu");
            phase_=Phase::open;return SDLK_DOWN;
        case Phase::open:
            Check(live.menu_present && !live.started && !live.load.visible,"title load navigation failed");
            phase_=Phase::select;return SDLK_RETURN;
        case Phase::select:
            Check(live.menu_present && live.load.visible && !live.load.confirmation_visible,"title load window did not open");
            Check(live.load.hovered_slot && *live.load.hovered_slot==first_slot_,"title load did not select first valid slot");
            phase_=Phase::confirm;return SDLK_RETURN;
        case Phase::confirm:
            Check(live.load.visible && live.load.confirmation_visible && live.load.confirmation_yes &&
                  live.load.pending_slot && *live.load.pending_slot==first_slot_,"title load confirmation does not own selected slot");
            phase_=Phase::loading;return SDLK_RETURN;
        case Phase::loading:
            if(live.dispatched_slot)Check(*live.dispatched_slot==first_slot_,"title load dispatched wrong slot");
            if(!live.scene_ready)return {};
            Check(live.started && !live.menu_present && live.dispatched_slot && *live.dispatched_slot==first_slot_ &&
                  live.world==expected_world_ && live.scene==expected_scene_,"title load target scene mismatch");
            phase_=Phase::done;return {};
        case Phase::done:return {};
        }
        throw std::logic_error("title load test invalid phase");
    }
};

struct TitleExitTestObservation {
    bool title_ready{},menu_present{},started{},running{true},runtime_failed{},exit_action_observed{};
};
class TitleExitInputDriver final {
    unsigned phase_{};
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
public:
    bool Complete()const noexcept{return phase_==4;}
    std::optional<SDL_Keycode> Step(const TitleExitTestObservation& live){
        Check(!live.runtime_failed,"title exit runtime failure");
        if(phase_==0 && !live.title_ready)return {};
        if(phase_<3)Check(live.menu_present && !live.started && live.running,"title exit expected initial menu");
        if(phase_==0 || phase_==1){++phase_;return SDLK_DOWN;}
        if(phase_==2){++phase_;return SDLK_RETURN;}
        if(phase_==3){Check(live.exit_action_observed && !live.running && !live.started,"title exit action did not stop the application");++phase_;}
        return {};
    }
};
}
