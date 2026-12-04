#include "core/combat/combat_stunt_action_effects.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_stunt_effect_events.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"
#include "core/combat/combat_effect_config_keys.h"
#include "core/combat/stunt_action_task.h"
#include <bit>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct CombatStuntActionEffects::Impl final:pal4::IStuntActionProcessRuntime {
    struct Effect {EffectPlayback::Handle handle;std::uint32_t cast{},target{},attached{};bool registered{};};
    ObjectMemory& memory;CombatActorRegistry& actors;CombatActorEffectOwner& attachments;EffectPlayback& playback;
    pal4::IStuntTaskRuntime& stunt;const std::uint32_t child,record,kind;std::string resource,hook;
    Ready ready;RequireSystem require_system;CombatStuntActionEffects::ReadWord read_word;
    CombatStuntActionEffects::EventActor event_actor;CombatStuntActionEffects::CallActor call_actor;
    CombatStuntActionEffects::ActorImage actor_image;SameStage same_stage;
    std::map<std::uint32_t,Effect> effects;std::uint32_t next{1};
    std::vector<std::uint32_t> candidates;std::size_t cursor{};bool iterator_active{};
    CombatStuntEffectEvents events;
    Impl(ObjectMemory& m,CombatActorRegistry& a,CombatActorEffectOwner& o,EffectPlayback& p,CombatEffectMessageOwner& messages,pal4::NativeScriptEventRouter& router,pal4::IStuntTaskRuntime& s,
         std::uint32_t c,std::uint32_t r,std::uint32_t k,std::string name,std::string bind,Ready ready_fn,RequireSystem system_fn,
         CombatStuntActionEffects::ReadWord read,CombatStuntActionEffects::EventActor actor,CombatStuntActionEffects::CallActor call,CombatStuntActionEffects::ActorImage image,SameStage stage)
        :memory(m),actors(a),attachments(o),playback(p),stunt(s),child(c),record(r),kind(k),resource(std::move(name)),hook(std::move(bind)),
         ready(std::move(ready_fn)),require_system(std::move(system_fn)),read_word(std::move(read)),event_actor(std::move(actor)),call_actor(std::move(call)),actor_image(std::move(image)),same_stage(std::move(stage)),events(p,messages,router,*this,s){
        if(!child || !record || kind>5u || ((kind==3u || kind==4u) && !same_stage) || !ready || !require_system || !read_word || !event_actor || !call_actor || !actor_image || memory.ReadDword(child+324u)!=record)
            throw std::invalid_argument("unsupported or invalid Stunt effect action");
        playback.BindFinishListener(this,[this](auto handle,auto){
            for(auto it=effects.begin();it!=effects.end();++it)if(it->second.handle.id==handle.id && it->second.handle.system==handle.system){effects.erase(it);break;}
        });
    }
    ~Impl(){playback.UnbindFinishListener(this);events.Unregister(child);}
    std::uint32_t Actor(std::uint32_t address)const{
        constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
        if(address<=base || (address-base)%stride)throw std::invalid_argument("Stunt effect actor address");
        const auto id=(address-base)/stride;if(!actors.Contains(id))throw std::invalid_argument("retired Stunt effect actor");return id;
    }
    Effect& At(std::uint32_t token){auto it=effects.find(token);if(it==effects.end())throw std::out_of_range("Stunt effect token");return it->second;}
    std::uint32_t New(Effect effect){if(!next)throw std::overflow_error("Stunt effect tokens exhausted");const auto token=next++;effects.emplace(token,effect);return token;}
    std::uint32_t ReadWord(std::uint32_t a)override{return read_word(a);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    void WriteFloat(std::uint32_t a,float v)override{memory.WriteDword(a,std::bit_cast<std::uint32_t>(v));}
    std::string_view StuntName(std::uint32_t a)override{if(a!=record+196u)throw std::invalid_argument("Stunt hook field");return hook;}
    std::uint32_t StuntTargetKind(std::uint32_t a)override{if(a!=record)throw std::invalid_argument("Stunt record");return kind;}
    bool ActorReady(std::uint32_t a)override{return ready(Actor(a));}
    std::uint32_t EmptyEffect()override{return New({{0xffffffffu,0u}});}
    std::uint32_t ExecuteEffect(std::uint32_t command,std::uint32_t target,std::uint32_t context)override{
        if(command!=record+176u || context!=record+192u)throw std::invalid_argument("Stunt effect record fields");
        if(resource.empty())return EmptyEffect();
        const auto id=Actor(target);const auto h=attachments.CreateNamed(id,actor_image(id),resource,hook);
        try{return New({{h.id,h.owner}});}catch(...){auto copy=EffectPlayback::Handle{h.id,h.owner};playback.Release(copy,true);throw;}
    }
    bool NeedsUpdate(std::uint32_t token)override{return playback.Contains(At(token).handle);}
    void BindEffect(std::uint32_t token,std::string_view key,std::uint32_t value)override{
        auto& entry=At(token);
        if(key==pal4::CombatEffectConfigKeys::Cast){if(value!=child || entry.cast)throw std::invalid_argument("Stunt effect Cast");entry.cast=value;}
        else if(key==pal4::CombatEffectConfigKeys::Target){(void)Actor(value);if(!entry.cast || entry.target)throw std::invalid_argument("Stunt effect Target");entry.target=value;events.Register(child,entry.handle,token);entry.registered=true;}
        else throw std::invalid_argument("Stunt effect binding key");
    }
    void ReleaseEffect(std::uint32_t token)override{const auto& e=At(token);if(!e.registered)effects.erase(token);}
    std::uint32_t ConfigValue(std::uint32_t token,std::string_view key)override{
        const auto& entry=At(token);
        if(key==pal4::CombatEffectConfigKeys::Cast)return entry.cast;
        if(key==pal4::CombatEffectConfigKeys::Target)return entry.target;
        if(key==pal4::CombatEffectConfigKeys::AttachedCast)return entry.attached;
        throw std::invalid_argument("Stunt effect config key");
    }
    int ResetAnimationEffect(std::uint32_t token)override{(void)At(token);return 0;}
    std::uint32_t EventActor(std::uint32_t event)override{return event_actor(event);}
    std::uint32_t CallActor(std::uint32_t actor,std::uint32_t slot,std::uint32_t argument)override{return call_actor(actor,slot,argument);}
    void PrepareImmediateStunt()override{require_system();}
    std::uint32_t TargetIterator(std::uint32_t target)override{
        if((kind!=3u && kind!=4u) || !same_stage || iterator_active)throw std::logic_error("invalid Stunt effect iterator start");
        auto stage=same_stage(Actor(target));
        for(auto id:stage)if(!id || id>0x7ffffu || !actors.Contains(id))throw std::invalid_argument("foreign Stunt stage actor");
        candidates=std::move(stage);cursor=0;iterator_active=true;return 1u;
    }
    void ValidateIterator(std::uint32_t i)const{
        if(i!=1u || !iterator_active)throw std::invalid_argument("foreign Stunt effect iterator");
    }
    bool IteratorEmpty(std::uint32_t i)override{ValidateIterator(i);return candidates.empty();}
    bool IteratorAtEnd(std::uint32_t i)override{ValidateIterator(i);return cursor>=candidates.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{
        if(IteratorAtEnd(i))throw std::out_of_range("Stunt effect iterator exhausted");
        return 0x80000000u+candidates[cursor]*0x1000u;
    }
    void IteratorNext(std::uint32_t i)override{
        if(IteratorAtEnd(i))throw std::out_of_range("Stunt effect iterator exhausted");
        ++cursor;
    }
    int ReleaseIterator(std::uint32_t i)override{
        ValidateIterator(i);candidates.clear();cursor=0;iterator_active=false;return 0;
    }
};
CombatStuntActionEffects::CombatStuntActionEffects(ObjectMemory& m,CombatActorRegistry& a,CombatActorEffectOwner& o,EffectPlayback& p,CombatEffectMessageOwner& messages,pal4::NativeScriptEventRouter& router,pal4::IStuntTaskRuntime& s,std::uint32_t c,std::uint32_t r,std::uint32_t k,std::string effect,std::string hook,Ready ready,RequireSystem system,ReadWord read,EventActor actor,CallActor call,ActorImage image,SameStage stage)
    :impl_(std::make_unique<Impl>(m,a,o,p,messages,router,s,c,r,k,std::move(effect),std::move(hook),std::move(ready),std::move(system),std::move(read),std::move(actor),std::move(call),std::move(image),std::move(stage))){}
CombatStuntActionEffects::~CombatStuntActionEffects()=default;
bool CombatStuntActionEffects::AttachedEffectMessage(EffectPlayback::Handle handle,std::string_view name){
    auto& p=*impl_;if(!p.playback.Contains(handle) || p.playback.AttachedCast(handle)!=p.child)return false;
    const auto token=p.New({handle,0u,0u,p.child,false});
    struct Guard{Impl& owner;std::uint32_t token;~Guard(){owner.effects.erase(token);}} guard{p,token};
    (void)pal4::StuntActionTask::HandleAnimationEvent(p.child,token,name,p,p.stunt);return true;
}
pal4::IStuntActionProcessRuntime& CombatStuntActionEffects::Runtime() noexcept{return *impl_;}
}
