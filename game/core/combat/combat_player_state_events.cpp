#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_player_model.h"
#include "core/scripting/native_script_event_router.h"
#include <array>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct CombatPlayerStateEvents::Impl {
    struct Receiver final:ICombatLiveStatEvents,ICombatPlayerStatBinding {
        Impl& owner;ICombatLiveStatEvents* actual{};ICombatPlayerStateServices* services{};CombatActorRegistry* registry{};CombatPlayerModel* model{};std::uint32_t actor{};
        Receiver(Impl& p,ICombatLiveStatEvents& a):owner(p),actual(&a){}
        Receiver(Impl& p,ICombatPlayerStateServices& a):owner(p),services(&a){}
        void Check()const{if(!registry || !actor || &registry->Player(actor)!=model)throw std::logic_error("Player stat event before actor registration");}
        void BindActor(CombatActorRegistry& r,std::uint32_t id,CombatPlayerModel& player)override{
            if(registry || &r.Player(id)!=&player)throw std::invalid_argument("Player stat registration mismatch");
            registry=&r;model=&player;actor=id;
        }
        void UnbindActor(CombatActorRegistry& r,std::uint32_t id,CombatPlayerModel& player)override{
            if(registry!=&r || actor!=id || model!=&player || &r.Player(id)!=&player)throw std::invalid_argument("Player stat retirement mismatch");
            for(const auto& [token,record]:owner.records){(void)token;if(record.actor==actor)throw std::logic_error("Player stat event still dispatching");}
            registry=nullptr;model=nullptr;actor=0u;
        }
        void Emit(std::string_view name,std::uint32_t index,std::int32_t previous,std::int32_t requested){
            Check();
            auto lease=registry->Retain(actor);owner.Emit(name,{actor,index,previous,requested});
        }
        void MirrorCurrentStat4(std::int32_t value)override{Check();if(services)services->MirrorLevel(*model,actor,value);else actual->MirrorCurrentStat4(value);}
        void HealthStateChanged(std::int32_t previous,std::int32_t current)override{
            Check();if(actual)actual->HealthStateChanged(previous,current);Emit("re_state_changed",4u,previous,current);
        }
        void BecameAlive()override{Check();if(services)services->BecomeAlive(*model,actor);else actual->BecameAlive();}
        void CurrentStatChanged(std::uint32_t index,std::int32_t previous,std::int32_t requested)override{
            Check();if(actual)actual->CurrentStatChanged(index,previous,requested);Emit("re_attr_int_ext_changed",index,previous,requested);
        }
    };
    pal4::NativeScriptEventRouter& router;std::array<std::unique_ptr<Receiver>,4> receivers;
    std::map<std::uint32_t,CombatStatEventRecord> records;std::uint32_t next{1u};
    explicit Impl(pal4::NativeScriptEventRouter& r):router(r){static const int domain{};router.ClaimTypedPayloadOwner(this,&domain);}
    ~Impl(){for(const auto& r:receivers)if(r && r->registry)std::terminate();router.ReleaseTypedPayloadOwner(this);}
    void Emit(std::string_view name,CombatStatEventRecord record){
        if(!next)throw std::overflow_error("Player stat event tokens exhausted");
        const auto token=next++;
        records.emplace(token,record);struct Guard{Impl& p;std::uint32_t id;~Guard(){p.records.erase(id);}} guard{*this,token};
        (void)router.DispatchTyped(name,token,this);
    }
};
CombatPlayerStateEvents::CombatPlayerStateEvents(pal4::NativeScriptEventRouter& router):impl_(std::make_unique<Impl>(router)){}
CombatPlayerStateEvents::~CombatPlayerStateEvents()=default;
ICombatLiveStatEvents& CombatPlayerStateEvents::Receiver(std::uint32_t slot,ICombatLiveStatEvents& actual){
    if(slot>=impl_->receivers.size() || impl_->receivers[slot])throw std::invalid_argument("Player stat receiver slot");
    auto receiver=std::make_unique<Impl::Receiver>(*impl_,actual);auto& result=*receiver;impl_->receivers[slot]=std::move(receiver);return result;
}
ICombatLiveStatEvents& CombatPlayerStateEvents::Receiver(std::uint32_t slot,ICombatPlayerStateServices& actual){
    if(slot>=impl_->receivers.size() || impl_->receivers[slot])throw std::invalid_argument("Player stat receiver slot");
    auto receiver=std::make_unique<Impl::Receiver>(*impl_,actual);auto& result=*receiver;impl_->receivers[slot]=std::move(receiver);return result;
}
bool CombatPlayerStateEvents::OwnsCurrentPayload(std::uint32_t token)const noexcept{
    return impl_->router.CurrentTypedPayloadOwner()==impl_.get() && impl_->records.contains(token);
}
const CombatStatEventRecord& CombatPlayerStateEvents::Record(std::uint32_t token)const{
    if(!OwnsCurrentPayload(token))throw std::invalid_argument("expired or foreign Player stat event");
    return impl_->records.at(token);
}
}
