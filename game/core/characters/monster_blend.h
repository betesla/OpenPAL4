#pragma once
#include "core/scripting/script_monster_blend.h"
#include "core/characters/actor_playback.h"
#include "core/scripting/script_stack.h"
#include "core/math/float_interpolator.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <limits>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
// A hidden scene monster can have no selected action yet. There is no source
// animation to interpolate in that case; select the requested initial clip.
inline bool SelectMonsterBlendAction(ActorPlayback& playback,std::string_view action,float duration){
    return playback.Clip()<0 ? playback.Select(action) : playback.SelectBlended(action,duration);
}
// Scene-specific identities and material resources must outlive the wait owner.
struct MonsterBlendBackend {
    virtual ~MonsterBlendBackend()=default;
    virtual unsigned Find(std::string_view)=0;
    virtual std::string_view Name(unsigned)=0;
    virtual unsigned FindInfo(std::string_view)=0;
    virtual void Leave(unsigned)=0;
    virtual void Enter(unsigned)=0;
    virtual void SetActive(unsigned)=0;
    virtual bool Select(unsigned,std::string_view,float)=0;
    virtual void Replace(unsigned,unsigned)=0;
    virtual void SetColor(unsigned,unsigned)=0;
};
class MonsterBlends final:private pal4::IScriptMonsterBlendRuntime {
    struct Handler {pal4::ObjectBlendWaitState state{};ScriptToken token{};bool blocking{},closed{};};
    MonsterBlendBackend& backend_;std::unique_ptr<Handler> pending_;std::vector<std::unique_ptr<Handler>> handlers_;ScriptToken starting_{};
    static constexpr unsigned manager=0x3000,executor=0x4000;
    static void Require(bool v,const char* s){if(!v)throw std::logic_error(s);}
    unsigned MonsterManager()override{return manager;}
    unsigned FindMonster(unsigned m,std::string_view n)override{Require(m==manager,"monster blend manager");return backend_.Find(n);}
    pal4::ObjectBlendWaitState* AllocateWait(unsigned n)override{Require(n==sizeof(pal4::ObjectBlendWaitState)&&!pending_,"monster blend allocation");pending_=std::make_unique<Handler>();pending_->token=starting_;return &pending_->state;}
    unsigned ScriptExecutor()override{return executor;}
    void ConstructWait(pal4::ObjectBlendWaitState& s,std::uint8_t mode,unsigned q)override{Require(pending_&&&pending_->state==&s&&mode<=1&&q==executor+0x54,"monster blend construction");pending_->blocking=mode!=0;}
    void FlushWait(pal4::ObjectBlendWaitState& s)override{Require(pending_&&&pending_->state==&s,"monster blend flush");}
    unsigned AddHandler(unsigned q,pal4::ObjectBlendWaitState* s)override{Require(q==executor+0x54&&pending_&&&pending_->state==s,"monster blend registration");handlers_.push_back(std::move(pending_));return 1;}
    void SetMaterialFlags(unsigned a,unsigned c)override{backend_.SetColor(a,c);}
    void LeaveCharacter(unsigned a)override{backend_.Leave(a);}
    void EnterCharacter(unsigned a)override{backend_.Enter(a);}
    void SetStateFlag(unsigned a,unsigned flag)override{Require(flag==1,"monster blend flag");backend_.SetActive(a);}
    std::string_view MonsterName(unsigned a)override{return backend_.Name(a);}
    unsigned FindMonsterInfo(unsigned m,std::string_view n)override{Require(m==manager,"monster blend info manager");return backend_.FindInfo(n);}
    bool SetAction(unsigned a,std::string_view n,float b)override{return backend_.Select(a,n,b);}
    void ReplaceComponent(unsigned a,unsigned i,unsigned mode)override{Require(mode==1,"monster blend component mode");backend_.Replace(a,i);}
    std::uint8_t InterpolateAlpha(float a,float b,float x)override{struct Math:pal4::IFloatInterpolationRuntime{double CosineApproximation(float)override{throw std::logic_error("unexpected cosine");}} math;const auto v=pal4::FloatInterpolator::Interpolate(a,b,x,0,math);const auto n=(!std::isfinite(v)||v < -2147483648.0||v >= 2147483648.0)?std::numeric_limits<std::int32_t>::min():static_cast<std::int32_t>(v);return static_cast<std::uint8_t>(n);}
    void CloseWait(pal4::ObjectBlendWaitState& s)override{for(auto& h:handlers_)if(&h->state==&s){h->closed=true;return;}throw std::logic_error("foreign monster blend handler");}
public:
    explicit MonsterBlends(MonsterBlendBackend& b):backend_(b){}
    ~MonsterBlends(){try{Clear();}catch(...){std::terminate();}}
    ScriptResponse Start(ScriptToken token,std::string_view name,float duration,bool wait,bool in){Require(name.find('\0')==std::string_view::npos&&std::isfinite(duration),"invalid monster blend");starting_=token;try{pal4::ScriptMonsterBlend b(*this);const auto id=in?b.BlendIn(name,duration,wait):b.BlendOut(name,duration,wait);return {{},id!=0&&wait};}catch(...){pending_.reset();throw;}}
    std::vector<ScriptToken> Advance(float elapsed){Require(std::isfinite(elapsed)&&elapsed>=0,"invalid monster blend elapsed");std::vector<ScriptToken> done;pal4::ScriptMonsterBlend b(*this);for(auto& h:handlers_){if(h->state.vtable_address==pal4::ScriptMonsterBlend::kInVtable)b.UpdateIn(h->state,elapsed);else b.UpdateOut(h->state,elapsed);if(h->closed&&h->blocking)done.push_back(h->token);}std::erase_if(handlers_,[](const auto& h){return h->closed;});return done;}
    bool Cancel(ScriptToken token){pal4::ScriptMonsterBlend b(*this);for(auto& h:handlers_)if(!h->closed&&h->blocking&&h->token==token){if(h->state.vtable_address==pal4::ScriptMonsterBlend::kInVtable)b.FinishIn(h->state);else b.FinishOut(h->state);std::erase_if(handlers_,[](const auto& x){return x->closed;});return true;}return false;}
    void Clear(){pal4::ScriptMonsterBlend b(*this);for(auto& h:handlers_)if(!h->closed){if(h->state.vtable_address==pal4::ScriptMonsterBlend::kInVtable)b.FinishIn(h->state);else b.FinishOut(h->state);}handlers_.clear();pending_.reset();}
};
}
