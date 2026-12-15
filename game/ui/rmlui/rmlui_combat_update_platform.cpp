#include "rmlui_combat_update_platform.h"
#include "rmlui_combat_activities.h"
#include "core/session/game_session.h"
#include "core/scene/application_states.h"
#include "core/combat/system_owner.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct RmlCombatUpdatePlatform::Impl {
    portable::ChapterHost& host;
    portable::ChapterApplicationStates& application;
    RmlCombatActivities& activities;
    std::function<void()> render;
    portable::ChapterCombatUpdateHost update;
    float elapsed{};
    bool updating{},gameOver{};
    Impl(portable::ChapterHost& h,portable::ChapterApplicationStates& a,
         portable::ChapterCombatSystemOwner& system,RmlCombatActivities& f,
         std::function<void()> draw,RmlCombatUpdatePlatform& platform)
        :host(h),application(a),activities(f),render(std::move(draw)),update(a,system.Frame(),platform){
        if(h.application_states.get()!=&a || !render)
            throw std::invalid_argument("Rml Combat update requires live application and UI");
    }
};
RmlCombatUpdatePlatform::RmlCombatUpdatePlatform(portable::ChapterHost& host,
    portable::ChapterApplicationStates& application,portable::ChapterCombatSystemOwner& system,
    RmlCombatActivities& activities,std::function<void()> render)
    :impl_(std::make_unique<Impl>(host,application,system,activities,std::move(render),*this)){}
RmlCombatUpdatePlatform::~RmlCombatUpdatePlatform()=default;
portable::ICombatSceneUpdateHost& RmlCombatUpdatePlatform::SceneUpdateHost() noexcept{return impl_->update;}
void RmlCombatUpdatePlatform::UpdateCombatUi(double elapsed){
    auto& p=*impl_;
    if(p.updating || !std::isfinite(elapsed) || elapsed<0.0 || elapsed>std::numeric_limits<float>::max())
        throw std::invalid_argument("Combat UI requires finite elapsed time without reentry");
    p.updating=true;struct Guard{bool& value;~Guard(){value=false;}} guard{p.updating};
    p.elapsed=static_cast<float>(elapsed);
    p.activities.Advance(p.elapsed);
}
void RmlCombatUpdatePlatform::CleanupCombatScriptCache(){impl_->host.game_script_bytes.Clear();}
void RmlCombatUpdatePlatform::RequestAlternateFailureState(){
    auto& p=*impl_;
    if(p.gameOver || p.application.CurrentStateId()!=3u)
        throw std::logic_error("PALIV_GAME_OVER request is repeated or outside Combat");
    p.gameOver=true;
}
void RmlCombatUpdatePlatform::RenderUi(){impl_->render();}
float RmlCombatUpdatePlatform::Elapsed()const noexcept{return impl_->elapsed;}
bool RmlCombatUpdatePlatform::TakeGameOverRequest(){
    auto& p=*impl_;if(p.updating)throw std::logic_error("Game-over transition must follow Combat UI update");
    return std::exchange(p.gameOver,false);
}
}
