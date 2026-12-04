#include "core/combat/combat_magic_action_effects.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_magic_effect_events.h"
#include "core/objects/object_memory.h"
#include "core/combat/combat_effect_config_keys.h"
#include "core/combat/magic_action_task.h"
#include <bit>
#include <map>
#include <stdexcept>
namespace pal4::portable {
struct CombatMagicActionEffects::Impl final:pal4::IMagicActionProcessRuntime {
    struct Effect{EffectPlayback::Handle handle;std::uint32_t cast{},target{},attached{};bool registered{};};
    ObjectMemory& memory;CombatActorRegistry& actors;CombatActorEffectOwner& attachments;EffectPlayback& playback;
    pal4::ICastMagicTaskRuntime& cast;const std::uint32_t child,record,kind;std::string resource,hook;
    Ready ready;RequireSystem require_system;CombatMagicActionEffects::ReadWord read;CombatMagicActionEffects::EventActor event_actor;ActorImage actor_image;SameStage same_stage;
    std::map<std::uint32_t,Effect> effects;std::uint32_t next{1};std::vector<std::uint32_t> candidates;std::size_t cursor{};bool iterator_active{};
    CombatMagicEffectEvents events;
    Impl(ObjectMemory& m,CombatActorRegistry& a,CombatActorEffectOwner& o,EffectPlayback& p,CombatEffectMessageOwner& messages,
        pal4::NativeScriptEventRouter& router,pal4::ICastMagicTaskRuntime& c,std::uint32_t task,std::uint32_t r,std::uint32_t k,
        std::string name,std::string bind,Ready rf,RequireSystem sf,CombatMagicActionEffects::ReadWord rd,CombatMagicActionEffects::EventActor ea,ActorImage image,SameStage stage)
        :memory(m),actors(a),attachments(o),playback(p),cast(c),child(task),record(r),kind(k),resource(std::move(name)),hook(std::move(bind)),
         ready(std::move(rf)),require_system(std::move(sf)),read(std::move(rd)),event_actor(std::move(ea)),actor_image(std::move(image)),same_stage(std::move(stage)),events(p,messages,router,*this,c){
        if(!child || !record || kind<1u || kind>4u || !ready || !require_system || !read || !event_actor || !actor_image || !same_stage || memory.ReadDword(child+324u)!=record)
            throw std::invalid_argument("unsupported or invalid Magic effect action");
        playback.BindFinishListener(this,[this](auto h,auto){for(auto it=effects.begin();it!=effects.end();++it)if(it->second.handle.id==h.id && it->second.handle.system==h.system){effects.erase(it);break;}});
    }
    ~Impl(){playback.UnbindFinishListener(this);events.Unregister(child);}
    std::uint32_t Actor(std::uint32_t address)const{constexpr std::uint32_t base=0x80000000u,stride=0x1000u;if(address<=base || (address-base)%stride)throw std::invalid_argument("Magic effect actor address");const auto id=(address-base)/stride;if(!actors.Contains(id))throw std::invalid_argument("retired Magic effect actor");return id;}
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || !actors.Contains(id))throw std::invalid_argument("Magic effect actor");return 0x80000000u+id*0x1000u;}
    Effect& At(std::uint32_t token){return effects.at(token);}
    std::uint32_t New(Effect effect){if(!next)throw std::overflow_error("Magic effect token exhausted");const auto token=next++;effects.emplace(token,effect);return token;}
    std::uint32_t ReadWord(std::uint32_t a)override{return read(a);}
    std::string_view MagicName(std::uint32_t a)override{if(a!=record+140u)throw std::invalid_argument("Magic effect hook field");return hook;}
    std::uint32_t MagicMode(std::uint32_t a)override{if(a!=record)throw std::invalid_argument("Magic effect record");return kind;}
    bool ActorReady(std::uint32_t a)override{return ready(Actor(a));}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    void WriteFloat(std::uint32_t a,float v)override{memory.WriteDword(a,std::bit_cast<std::uint32_t>(v));}
    std::uint32_t EmptyEffect()override{return New({{0xffffffffu,0u}});}
    std::uint32_t ExecuteEffect(std::uint32_t command,std::uint32_t target,std::uint32_t context)override{
        if(command!=record+120u || context!=record+136u)throw std::invalid_argument("Magic effect record fields");
        if(resource.empty())return EmptyEffect();
        const auto id=Actor(target);const auto h=attachments.CreateNamed(id,actor_image(id),resource,hook);
        try{return New({{h.id,h.owner}});}catch(...){auto copy=EffectPlayback::Handle{h.id,h.owner};playback.Release(copy,true);throw;}
    }
    bool NeedsUpdate(std::uint32_t token)override{return playback.Contains(At(token).handle);}
    void BindEffect(std::uint32_t token,std::string_view key,std::uint32_t value)override{auto& e=At(token);
        if(key==pal4::CombatEffectConfigKeys::Cast){if(value!=child || e.cast)throw std::invalid_argument("Magic effect Cast");e.cast=value;}
        else if(key==pal4::CombatEffectConfigKeys::Target){(void)Actor(value);if(!e.cast || e.target)throw std::invalid_argument("Magic effect Target");e.target=value;events.Register(child,e.handle,token);e.registered=true;}
        else throw std::invalid_argument("Magic effect binding key");}
    void ReleaseEffect(std::uint32_t token)override{if(!At(token).registered)effects.erase(token);}
    std::uint32_t ConfigValue(std::uint32_t token,std::string_view key)override{const auto& e=At(token);if(key==pal4::CombatEffectConfigKeys::Cast)return e.cast;if(key==pal4::CombatEffectConfigKeys::Target)return e.target;if(key==pal4::CombatEffectConfigKeys::AttachedCast)return e.attached;throw std::invalid_argument("Magic effect config key");}
    int ResetAnimationEffect(std::uint32_t token)override{(void)At(token);return 0;}
    std::uint32_t EventActor(std::uint32_t event)override{return event_actor(event);}
    void PrepareImmediateCast()override{require_system();}
    std::uint32_t TargetIterator(std::uint32_t target)override{if(iterator_active)throw std::logic_error("Magic effect iterator reentered");candidates=same_stage(Actor(target));for(auto id:candidates)(void)Address(id);cursor=0;iterator_active=true;return 1u;}
    bool IteratorEmpty(std::uint32_t i)override{if(i!=1u || !iterator_active)throw std::invalid_argument("Magic effect iterator");return candidates.empty();}
    bool IteratorAtEnd(std::uint32_t i)override{if(i!=1u || !iterator_active)throw std::invalid_argument("Magic effect iterator");return cursor>=candidates.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Magic effect iterator");return Address(candidates[cursor]);}
    void IteratorNext(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Magic effect iterator");++cursor;}
    int ReleaseIterator(std::uint32_t i)override{if(i!=1u || !iterator_active)throw std::invalid_argument("Magic effect iterator");candidates.clear();cursor=0;iterator_active=false;return 0;}
};
CombatMagicActionEffects::CombatMagicActionEffects(ObjectMemory& m,CombatActorRegistry& a,CombatActorEffectOwner& o,EffectPlayback& p,CombatEffectMessageOwner& msg,pal4::NativeScriptEventRouter& r,pal4::ICastMagicTaskRuntime& cast,std::uint32_t child,std::uint32_t record,std::uint32_t kind,std::string effect,std::string hook,Ready ready,RequireSystem system,ReadWord read,EventActor actor,ActorImage image,SameStage stage)
    :impl_(std::make_unique<Impl>(m,a,o,p,msg,r,cast,child,record,kind,std::move(effect),std::move(hook),std::move(ready),std::move(system),std::move(read),std::move(actor),std::move(image),std::move(stage))){}
CombatMagicActionEffects::~CombatMagicActionEffects()=default;
pal4::IMagicActionProcessRuntime& CombatMagicActionEffects::Runtime()noexcept{return *impl_;}
bool CombatMagicActionEffects::AttachedEffectMessage(EffectPlayback::Handle handle,std::string_view name){auto& p=*impl_;if(!p.playback.Contains(handle) || p.playback.AttachedCast(handle)!=p.child)return false;const auto token=p.New({handle,0u,0u,p.child,false});struct Guard{Impl& p;std::uint32_t token;~Guard(){p.effects.erase(token);}} guard{p,token};(void)pal4::MagicActionTask::HandleAnimationEvent(p.child,token,name,p,p.cast);return true;}
}
