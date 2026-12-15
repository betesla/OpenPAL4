#include "core/characters/controller_invincibility.h"
#include "core/characters/controller.h"
#include "core/characters/pal_actor_control.h"
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
ControllerInvincibility::ControllerInvincibility(ActorController& controller,EffectPlayback& playback)
    :controller_(controller),playback_(playback) {}
void ControllerInvincibility::Check(const std::uint32_t* handle) const {
    if(handle!=controller_.OriginalState().words.data()+186)throw std::invalid_argument("foreign invincibility handle");
}
void ControllerInvincibility::Enable(float seconds,Point3 position) {
    position_=position;
    (void)controller_.EnableOriginalInvincibility(seconds,*this);
}
bool ControllerInvincibility::NeedsUpdate(std::uint32_t* handle) {
    Check(handle);return playback_.Contains({handle[0],handle[1]});
}
void ControllerInvincibility::Update(std::uint32_t* handle) {
    Check(handle);EffectPlayback::Handle owned{handle[0],handle[1]};
    if(playback_.Contains(owned))playback_.Stop(owned);
    handle[0]=owned.id;handle[1]=owned.system;
}
void ControllerInvincibility::UpdatePosition(std::uint32_t* handle,std::uint32_t actor,Point3 position) {
    Check(handle);
    if(!actor || actor!=controller_.OriginalState().words[1])throw std::invalid_argument("foreign invincibility actor");
    playback_.SetPosition({handle[0],handle[1]},position);
}
void ControllerInvincibility::Advance(float elapsed,std::uint32_t actor,Point3 position) {
    if(!controller_.Initialized() || !actor || actor!=controller_.OriginalState().words[1])
        throw std::invalid_argument("foreign invincibility frame actor");
    if(!std::isfinite(elapsed) || elapsed<0)
        throw std::invalid_argument("invalid invincibility frame elapsed");
    for(float value:position)if(!std::isfinite(value))
        throw std::invalid_argument("invalid invincibility frame position");
    position_=position;
    pal4::PalActorControlFrame::UpdateInvincibility(*controller_.original_,elapsed,*this);
}
void ControllerInvincibility::UpdateEffectProperties(std::uint32_t* handle,std::uint32_t actor,bool&) {
    UpdatePosition(handle,actor,position_);
}
pal4::ActorControlEffectCreation ControllerInvincibility::CreateEffect(std::string_view name,std::uint32_t position,
    std::uint32_t repeats,std::uint32_t flag) {
    if(name!="invincible" || position!=controller_.OriginalState().words[1]+0xacu || repeats!=0xffffffffu || flag)
        throw std::invalid_argument("invalid invincibility effect arguments");
    auto handle=playback_.Create(name,-1,false);
    if(playback_.Contains(handle))playback_.SetPosition(handle,position_);
    return {{handle.id,handle.system},0};
}
void ControllerInvincibility::Clear() {
    auto* handle=controller_.original_->words.data()+186;
    Update(handle);
    handle[0]=0xffffffffu;
    handle[1]=0;
}
}
