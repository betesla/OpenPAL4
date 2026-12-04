#include "core/combat/combat_actor_renderables.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_roster.h"
#include "core/objects/object_memory.h"
#include "core/characters/actor_manager.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
struct CombatActorRenderables::Impl final:IAnimationEventQueueRuntime,IActorManagerRenderableServices {
    struct Entry {std::uint32_t actor{},queue{};CombatActorRegistry::Lease lease;};
    ObjectMemory& memory;CombatActorRegistry& registry;const CombatRoster& roster;
    IAnimationEventQueueActivityRuntime& activity;
    std::vector<Entry> players,monsters;
    bool busy{},closed{};
    struct Guard {bool& flag;explicit Guard(bool& value):flag(value){if(flag)throw std::logic_error("Combat activity queue reentered");flag=true;}~Guard(){flag=false;}};
    Impl(ObjectMemory& m,CombatActorRegistry& r,const CombatRoster& list,IAnimationEventQueueActivityRuntime& a)
        :memory(m),registry(r),roster(list),activity(a) {
        try {
            Synchronize();
        } catch(...) {Destroy(players);Destroy(monsters);throw;}
    }
    ~Impl(){if(busy)std::terminate();try{Close();}catch(...){std::terminate();}}
    void Create(std::vector<Entry>& list,std::uint32_t actor,CombatActorKind kind){
        if(!actor || registry.Kind(actor)!=kind)throw std::logic_error("Combat activity roster identity mismatch");
        auto lease=registry.Retain(actor);const auto queue=memory.Allocate(68u);
        try {(void)AnimationEventQueue::Construct(queue,0,*this);}
        catch(...) {(void)memory.Free(queue);throw;}
        list.push_back({actor,queue,std::move(lease)});
    }
    void Destroy(std::vector<Entry>& list){
        while(!list.empty()){
            auto& entry=list.back();(void)AnimationEventQueue::Destroy(entry.queue,*this);
            (void)memory.Free(entry.queue);list.pop_back();
        }
    }
    void RequireRoster() const {
        if(closed || players.size()!=roster.Players().size() || monsters.size()!=roster.Monsters().size())
            throw std::logic_error("Combat activity roster changed or closed");
        for(std::size_t i=0;i<players.size();++i)if(players[i].actor!=roster.Players()[i].actor)
            throw std::logic_error("Combat Player activity roster changed");
        for(std::size_t i=0;i<monsters.size();++i)if(monsters[i].actor!=roster.MonsterActor(i))
            throw std::logic_error("Combat Monster activity roster changed");
    }
    void Synchronize(){
        if(closed || players.size()>roster.Players().size() || monsters.size()>roster.Monsters().size())
            throw std::logic_error("Combat activity roster was retired before its queues");
        for(std::size_t i=0;i<players.size();++i)if(players[i].actor!=roster.Players()[i].actor)
            throw std::logic_error("Combat Player activity roster changed");
        for(std::size_t i=0;i<monsters.size();++i)if(monsters[i].actor!=roster.MonsterActor(i))
            throw std::logic_error("Combat Monster activity roster changed");
        players.reserve(roster.Players().size());monsters.reserve(roster.Monsters().size());
        while(players.size()<roster.Players().size())Create(players,roster.Players()[players.size()].actor,CombatActorKind::player);
        while(monsters.size()<roster.Monsters().size())Create(monsters,roster.MonsterActor(monsters.size()),CombatActorKind::monster);
    }
    Entry& Find(std::uint32_t actor){
        for(auto& e:players)if(e.actor==actor)return e;
        for(auto& e:monsters)if(e.actor==actor)return e;
        throw std::out_of_range("Combat activity actor is not in the first roster");
    }
    void Close(){if(closed)return;Guard guard(busy);Destroy(players);Destroy(monsters);closed=true;}
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    std::uint32_t ReadWord(std::uint32_t a)override{return memory.ReadDword(a);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    std::uint32_t Allocate(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t Free(std::uint32_t a)override{return memory.Free(a);}
    void DeleteAnimation(std::uint32_t a)override{activity.DeleteAnimation(a);}
    void AdvanceAnimation(std::uint32_t a,float d)override{activity.AdvanceAnimation(a,d);}
    void CallAnimationEvent(std::uint32_t a,std::uint32_t c)override{activity.CallAnimationEvent(a,c);}
    std::uint32_t AnimationFinished(std::uint32_t a)override{return activity.AnimationFinished(a);}
    void DispatchPlayers(std::uint32_t context)override{for(auto& e:players)(void)AnimationEventQueue::Dispatch(e.queue,context,*this);}
    void DispatchMonsters(std::uint32_t context)override{for(auto& e:monsters)(void)AnimationEventQueue::Dispatch(e.queue,context,*this);}
};
CombatActorRenderables::CombatActorRenderables(ObjectMemory& memory,CombatActorRegistry& registry,
    const CombatRoster& roster,IAnimationEventQueueActivityRuntime& activity)
    :impl_(std::make_unique<Impl>(memory,registry,roster,activity)){}
CombatActorRenderables::~CombatActorRenderables()=default;
void CombatActorRenderables::SynchronizeRoster(){auto& p=*impl_;Impl::Guard guard(p.busy);p.Synchronize();}
void CombatActorRenderables::Add(std::uint32_t actor,std::uint32_t activity,bool owned,bool delayed){
    auto& p=*impl_;p.RequireRoster();if(!activity || activity>std::numeric_limits<std::uint32_t>::max()-52u)throw std::invalid_argument("Combat activity identity is invalid");
    Impl::Guard guard(p.busy);auto& e=p.Find(actor);
    (void)p.memory.ReadDword(activity+48u);(void)p.memory.ReadDword(activity+52u);
    if(delayed)(void)AnimationEventQueue::AddWithDelay(e.queue,owned,activity,p);
    else (void)AnimationEventQueue::Add(e.queue,owned,activity,p);
}
void CombatActorRenderables::Update(float elapsed){
    auto& p=*impl_;p.RequireRoster();if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid Combat activity elapsed time");
    Impl::Guard guard(p.busy);
    for(auto& e:p.players)(void)AnimationEventQueue::Update(e.queue,elapsed,p);
    for(auto& e:p.monsters)(void)AnimationEventQueue::Update(e.queue,elapsed,p);
}
void CombatActorRenderables::UpdatePlayers(float elapsed){
    auto& p=*impl_;p.RequireRoster();if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid Combat activity elapsed time");
    Impl::Guard guard(p.busy);for(auto& e:p.players)(void)AnimationEventQueue::Update(e.queue,elapsed,p);
}
void CombatActorRenderables::UpdateMonsters(float elapsed){
    auto& p=*impl_;p.RequireRoster();if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid Combat activity elapsed time");
    Impl::Guard guard(p.busy);for(auto& e:p.monsters)(void)AnimationEventQueue::Update(e.queue,elapsed,p);
}
void CombatActorRenderables::Render(std::uint32_t context){
    auto& p=*impl_;p.RequireRoster();if(!context)throw std::invalid_argument("Combat activity render context is absent");
    Impl::Guard guard(p.busy);ActorManagerUpdate::UpdateRenderables(context,p);
}
std::size_t CombatActorRenderables::Count(std::uint32_t actor)const{
    auto& p=*impl_;p.RequireRoster();if(p.busy)throw std::logic_error("Combat activity queue is busy");return p.memory.ReadDword(p.Find(actor).queue+8u);
}
void CombatActorRenderables::Close(){impl_->Close();}
}
