#pragma once
#include "core/characters/player.h"
#include "core/characters/player_scene_scripts.h"
#include "core/scene/scene_object_resource.h"
#include "core/scripting/script_player_blend.h"
#include "core/scripting/script_stack.h"
#include "core/math/float_interpolator.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
struct PlayerBlendCompletion {ScriptToken token;};
// Borrows the active scene and roster; destroy before either is retired.
class PlayerBlends final:private pal4::IScriptPlayerBlendRuntime {
    struct Handler {pal4::PlayerBlendWaitState state{};ScriptToken token{};bool blocking{},closed{};};
    PlayerRoster& players_;PlayerSceneScripts& scene_;std::unique_ptr<Handler> pending_;std::vector<std::unique_ptr<Handler>> handlers_;ScriptToken starting_{};
    static constexpr unsigned manager=0x3000,executor=0x4000,arena=0x5000;
    static void Require(bool value,const char* text){if(!value)throw std::logic_error(text);}
    unsigned Index(unsigned actor)const{const auto i=players_.FindActorIdentity(actor);Require(i.has_value(),"foreign player blend actor");return *i;}
    unsigned PlayerManager()override{return manager;}
    unsigned PlayerByIndex(unsigned owner,int index)override{Require(owner==manager,"invalid player blend manager");return index>=0&&index<4?players_.ActorIdentity(static_cast<unsigned>(index)):0;}
    unsigned NpcManager()override{throw std::logic_error("player blend has no NPC owner");}
    unsigned NpcByName(unsigned,std::string_view)override{throw std::logic_error("player blend has no NPC owner");}
    std::string_view ActorName(unsigned)override{throw std::logic_error("player blend has no NPC owner");}
    unsigned NpcInfoByName(unsigned,std::string_view)override{throw std::logic_error("player blend has no NPC owner");}
    void ProcessNpcEvents(unsigned,unsigned,unsigned)override{throw std::logic_error("player blend has no NPC owner");}
    pal4::PlayerBlendWaitState* Allocate(unsigned size)override{Require(size==sizeof(pal4::PlayerBlendWaitState)&&!pending_,"invalid player blend allocation");pending_=std::make_unique<Handler>();pending_->token=starting_;return &pending_->state;}
    unsigned ScriptExecutor()override{return executor;}
    void Construct(pal4::PlayerBlendWaitState& state,std::uint8_t mode,unsigned queue)override{Require(pending_&&&pending_->state==&state&&mode<=1&&queue==executor+0x54,"invalid player blend construction");pending_->blocking=mode!=0;}
    void Flush(pal4::PlayerBlendWaitState& state)override{Require(pending_&&&pending_->state==&state&&(state.vtable_address==pal4::ScriptPlayerBlend::kOutVtable||state.vtable_address==pal4::ScriptPlayerBlend::kInVtable),"invalid player blend handler");}
    void SetMaterialFlags(unsigned actor,unsigned color)override{const auto resource=players_.Resource(Index(actor));Require(resource&&!resource->GraphicsRetired(),"player blend resource unavailable");resource->SetMaterialColor(color);}
    unsigned ArenaManager()override{return arena;}
    void RemoveFromArena(unsigned owner,unsigned actor)override{Require(owner==arena,"invalid player blend arena");scene_.LeaveBlendPlayer(Index(actor));}
    void AddToArena(unsigned owner,unsigned actor)override{Require(owner==arena,"invalid player blend arena");scene_.EnterBlendPlayer(Index(actor));}
    void SetStateFlag(unsigned actor,unsigned value)override{Require(value==1,"invalid player blend state");scene_.SetBlendPlayerActive(Index(actor));}
    float Interpolate(float from,float to,float fraction,unsigned mode)override{Require(mode==0,"invalid player blend interpolation");struct Math:pal4::IFloatInterpolationRuntime{double CosineApproximation(float)override{throw std::logic_error("unexpected cosine");}} math;return static_cast<float>(pal4::FloatInterpolator::Interpolate(from,to,fraction,0,math));}
    int ConvertAlpha(float value)override{if(!std::isfinite(value)||value < -2147483648.0||value>=2147483648.0)return std::numeric_limits<int>::min();return static_cast<int>(value);}
    void Close(pal4::PlayerBlendWaitState& state)override{for(auto& h:handlers_)if(&h->state==&state){h->closed=true;return;}throw std::logic_error("foreign player blend handler");}
    unsigned AddHandler(unsigned queue,pal4::PlayerBlendWaitState* state)override{Require(queue==executor+0x54&&pending_&&&pending_->state==state,"invalid player blend registration");handlers_.push_back(std::move(pending_));return 1;}
public:
    PlayerBlends(PlayerRoster& players,PlayerSceneScripts& scene):players_(players),scene_(scene){}
    ~PlayerBlends(){try{Clear();}catch(...){std::terminate();}}
    ScriptResponse Start(ScriptToken token,int index,float duration,bool wait,bool in){Require(std::isfinite(duration),"invalid player blend duration");starting_=token;try{pal4::ScriptPlayerBlend blend(*this);const auto added=in?blend.BlendIn(index,duration,wait):blend.BlendOut(index,duration,wait);return {{},added!=0&&wait};}catch(...){pending_.reset();throw;}}
    std::vector<PlayerBlendCompletion> Advance(float elapsed){Require(std::isfinite(elapsed)&&elapsed>=0,"invalid player blend time");std::vector<PlayerBlendCompletion> done;pal4::ScriptPlayerBlend blend(*this);for(auto& h:handlers_){if(h->state.vtable_address==pal4::ScriptPlayerBlend::kInVtable)blend.UpdateIn(h->state,elapsed);else blend.UpdateOut(h->state,elapsed);if(h->closed&&h->blocking)done.push_back({h->token});}std::erase_if(handlers_,[](const auto& h){return h->closed;});return done;}
    void Clear(){pal4::ScriptPlayerBlend blend(*this);for(auto& h:handlers_)if(!h->closed){if(h->state.vtable_address==pal4::ScriptPlayerBlend::kInVtable)blend.Cleanup(h->state);else blend.FinishOut(h->state);}handlers_.clear();pending_.reset();}
};
}
