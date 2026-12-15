#include "core/characters/npc_blend.h"
#include "core/scene/scene_npcs.h"
#include "core/scripting/script_player_blend.h"
#include "core/math/float_interpolator.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
namespace { void Require(bool v,const char* s){if(!v)throw std::logic_error(s);} }
struct NpcBlends::Impl final:pal4::IScriptPlayerBlendRuntime {
    struct Handler {pal4::PlayerBlendWaitState state{};ScriptToken token{};bool blocking{},closed{};};
    SceneNpcs& npcs;std::unique_ptr<Handler> pending;std::vector<std::unique_ptr<Handler>> handlers;ScriptToken starting{};
    static constexpr unsigned manager=0x3000,executor=0x4000,arena=0x5000;
    explicit Impl(SceneNpcs& n):npcs(n){}
    std::size_t Index(unsigned actor)const{Require(actor>=1 && actor<=npcs.States().size(),"invalid NPC blend actor");return actor-1;}
    unsigned PlayerManager()override{throw std::logic_error("NPC blend player unavailable");}
    unsigned PlayerByIndex(unsigned,int)override{throw std::logic_error("NPC blend player unavailable");}
    unsigned NpcManager()override{return manager;}
    unsigned NpcByName(unsigned m,std::string_view name)override{Require(m==manager,"NPC blend manager");auto s=npcs.States();for(unsigned i=0;i<s.size();++i)if(s[i].name==name)return i+1;return 0;}
    std::string_view ActorName(unsigned actor)override{return npcs.States()[Index(actor)].name;}
    unsigned NpcInfoByName(unsigned m,std::string_view name)override{return NpcByName(m,name);}
    void ProcessNpcEvents(unsigned actor,unsigned info,unsigned flag)override{Require(actor==info && flag==0,"NPC blend behavior identity");npcs.ValidateBlendBehavior(Index(actor));}
    pal4::PlayerBlendWaitState* Allocate(unsigned size)override{Require(size==sizeof(pal4::PlayerBlendWaitState)&&!pending,"NPC blend allocation");pending=std::make_unique<Handler>();pending->token=starting;return &pending->state;}
    unsigned ScriptExecutor()override{return executor;}
    void Construct(pal4::PlayerBlendWaitState& state,std::uint8_t mode,unsigned queue)override{Require(pending && &pending->state==&state && mode<=1 && queue==executor+0x54,"NPC blend construction");pending->blocking=mode!=0;}
    void Flush(pal4::PlayerBlendWaitState& state)override{Require(pending && &pending->state==&state && (state.vtable_address==pal4::ScriptPlayerBlend::kNpcOutVtable || state.vtable_address==pal4::ScriptPlayerBlend::kNpcInVtable),"NPC blend flush");}
    void SetMaterialFlags(unsigned actor,unsigned color)override{npcs.SetMaterialColor(Index(actor),color);}
    unsigned ArenaManager()override{return arena;}
    void RemoveFromArena(unsigned a,unsigned actor)override{Require(a==arena,"NPC blend arena");npcs.LeaveScriptNpc(Index(actor));}
    void AddToArena(unsigned a,unsigned actor)override{Require(a==arena,"NPC blend arena");npcs.EnterBlendNpc(Index(actor));}
    void SetStateFlag(unsigned actor,unsigned value)override{Require(value==1,"NPC blend state");npcs.SetBlendNpcActive(Index(actor));}
    float Interpolate(float from,float to,float fraction,unsigned mode)override{Require(mode==0,"NPC blend interpolation mode");struct Math:pal4::IFloatInterpolationRuntime{double CosineApproximation(float)override{throw std::logic_error("NPC blend unexpected cosine");}} math;return static_cast<float>(pal4::FloatInterpolator::Interpolate(from,to,fraction,0,math));}
    int ConvertAlpha(float value)override{if(!std::isfinite(value)||value < -2147483648.0||value>=2147483648.0)return std::numeric_limits<int>::min();return static_cast<int>(value);}
    void Close(pal4::PlayerBlendWaitState& state)override{for(auto& h:handlers)if(&h->state==&state){h->closed=true;return;}throw std::logic_error("NPC blend foreign handler");}
    unsigned AddHandler(unsigned queue,pal4::PlayerBlendWaitState* state)override{Require(queue==executor+0x54 && pending && &pending->state==state,"NPC blend registration");handlers.push_back(std::move(pending));return 1;}
};
NpcBlends::NpcBlends(SceneNpcs& npcs):impl_(std::make_unique<Impl>(npcs)){}
NpcBlends::~NpcBlends(){try{Clear();}catch(...){std::terminate();}}
ScriptResponse NpcBlends::Start(ScriptToken token,std::string_view name,float duration,bool wait){
    Require(name.find('\0')==std::string_view::npos&&std::isfinite(duration),"invalid NPC blend request");auto& p=*impl_;p.starting=token;
    try{const auto added=pal4::ScriptPlayerBlend(p).BlendNpcOut(name,duration,wait?1:0);return {{},added!=0&&wait};}catch(...){p.pending.reset();throw;}
}
ScriptResponse NpcBlends::StartIn(ScriptToken token,std::string_view name,float duration,bool wait){
    Require(name.find('\0')==std::string_view::npos&&std::isfinite(duration),"invalid NPC blend request");auto& p=*impl_;
    if(const auto actor=p.NpcByName(Impl::manager,name))p.npcs.ValidateBlendBehavior(p.Index(actor));
    p.starting=token;try{const auto added=pal4::ScriptPlayerBlend(p).BlendNpcIn(name,duration,wait?1:0);return {{},added!=0&&wait};}catch(...){p.pending.reset();throw;}
}
std::vector<NpcBlendCompletion> NpcBlends::Advance(float elapsed){Require(std::isfinite(elapsed)&&elapsed>=0,"invalid NPC blend time");auto& p=*impl_;std::vector<NpcBlendCompletion> result;pal4::ScriptPlayerBlend blend(p);for(auto& h:p.handlers){if(h->state.vtable_address==pal4::ScriptPlayerBlend::kNpcInVtable)blend.UpdateIn(h->state,elapsed);else blend.UpdateOut(h->state,elapsed);if(h->closed&&h->blocking)result.push_back({h->token,{}});}std::erase_if(p.handlers,[](const auto& h){return h->closed;});return result;}
void NpcBlends::RetireNpc(std::uint32_t handle){
    auto& p=*impl_;const auto actor=(handle-0x100000u)/0x1000u+1u;
    for(const auto& h:p.handlers)if(h->state.actor==actor && h->blocking && !h->closed)throw std::logic_error("NPC deletion conflicts with blocking blend");
    std::erase_if(p.handlers,[&](const auto& h){return h->state.actor==actor;});
}
void NpcBlends::Clear(){auto& p=*impl_;pal4::ScriptPlayerBlend blend(p);for(auto& h:p.handlers)if(!h->closed){if(h->state.vtable_address==pal4::ScriptPlayerBlend::kNpcInVtable)blend.Cleanup(h->state);else blend.FinishOut(h->state);}p.handlers.clear();p.pending.reset();}
}
