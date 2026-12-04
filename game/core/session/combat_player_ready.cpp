#include "combat_player_ready.h"
#include "core/characters/actor_manager_data_events.h"
#include "core/combat/combat_extended_actor_callbacks.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <utility>

struct ChapterCombatPlayerReady::Impl final:pal4::ICombatPlayerReadyRuntime,pal4::IActorReadyCandidateRuntime {
    static constexpr std::uint32_t owner=0x80000u,property=0x90000u,iterator=1u,routerToken=2u;
    pal4::portable::CombatStartOwner& start;pal4::portable::ChapterCombatSystemOwner& system;
    pal4::portable::CombatSkillExecution& skills;pal4::portable::CombatActorStartMotion& motion;
    pal4::portable::CombatJointEventOwner& joint;pal4::NativeScriptEventRouter& router;Decoder decoder;AutoAction auto_action;
    std::uint32_t subscription{},actor{},event{},ready{},control{};bool started{},busy{};
    std::vector<std::uint32_t> enemies;std::size_t cursor{};
    Impl(pal4::portable::CombatStartOwner& s,pal4::portable::ChapterCombatSystemOwner& c,
         pal4::portable::CombatSkillExecution& k,pal4::portable::CombatActorStartMotion& m,
         pal4::portable::CombatJointEventOwner& j,pal4::NativeScriptEventRouter& r,Decoder d,AutoAction action)
        :start(s),system(c),skills(k),motion(m),joint(j),router(r),decoder(std::move(d)),auto_action(std::move(action)){
        if(!decoder)throw std::invalid_argument("Player ready requires a typed decoder");
        subscription=router.Subscribe(router.Key("re_can_take_action"),2u,[this](auto payload){Handle(payload);});
    }
    ~Impl(){if(busy)std::terminate();if(subscription)(void)router.Unsubscribe(subscription);}
    void Source(std::uint32_t a)const{if(!busy || a!=actor)throw std::invalid_argument("Player ready source");}
    void Handle(std::uint32_t payload){
        if(busy)throw std::logic_error("Player ready event reentered");
        const auto id=decoder(payload);
        auto& registry=start.Registry();if(!registry.Contains(id) || registry.Kind(id)!=pal4::portable::CombatActorKind::player)throw std::invalid_argument("Player ready requires live Player");
        auto lease=registry.Retain(id);actor=id;event=payload;busy=true;
        struct Reset{Impl& p;~Reset(){p.enemies.clear();p.cursor=0;p.actor=p.event=0;p.busy=false;}} reset{*this};
        (void)pal4::CombatExtendedActorCallbacks::ProcessActorEvent(owner,payload,*this);
    }
    std::uint32_t ActorFromFacet(std::uint32_t e)override{if(!busy||e!=event)throw std::invalid_argument("Player ready event");return actor;}
    bool ProcessReadyCandidate(std::uint32_t a)override{Source(a);return pal4::ActorManagerDataEvents::Process(a,*this);}
    std::uint32_t CombatSystem()override{return system.Token();}
    bool IsCombatSystemInactive(std::uint32_t c)override{if(c!=system.Token())throw std::invalid_argument("Player ready system");return system.ReadByte(c+516u)!=0;}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{
        if(a==system.Token()+508u){system.WriteWord(a,v);return;}
        Source(v);if(a==owner+64u)ready=v;else if(a==owner+68u)control=v;else throw std::out_of_range("Player ready word");
    }
    void WriteByte(std::uint32_t a,std::uint8_t v)override{if(a!=owner+72u || v!=1u)throw std::invalid_argument("Player ready flag");started=true;}
    std::uint32_t ActorState(std::uint32_t a)override{Source(a);return skills.Property(a).Query244();}
    void ProcessActor(std::uint32_t a,std::uint32_t flags)override{Source(a);motion.Update(a,flags);}
    std::uint32_t ScriptEventRouter()override{return routerToken;}
    std::uint32_t ProcessActorEvent(std::uint32_t r,std::uint32_t key,std::uint32_t p,std::uint32_t mode)override{
        if(r!=routerToken || key!=0x8b62d4u || p!=event || mode!=1u)throw std::invalid_argument("Player ready UI publication");
        return joint.EmitUiControl(actor);
    }
    void FinalizeActor(std::uint32_t a)override{
        Source(a);
        if(!auto_action)throw std::logic_error("Player ready AI branch is not bound");
        auto_action(a);
    }
    std::uint32_t ResetActionComponent(std::uint32_t facet)override{if(facet!=actor+716u)throw std::invalid_argument("Player ready facet");start.ManagerEvents().SetProgress(actor,0.f);return 0;}
    std::uint32_t ReadWord(std::uint32_t a)override{if(a!=actor+800u)throw std::invalid_argument("Player ready property");return property;}
    bool IsActorReady(std::uint32_t a)override{
        Source(a);auto* stage=start.StageEntry();if(!stage)throw std::logic_error("Player ready stage missing");
        if(std::find(stage->PlayerStage().begin(),stage->PlayerStage().end(),a)==stage->PlayerStage().end())throw std::invalid_argument("Player ready source outside stage");
        const auto state=start.ManagerEvents().ActionState(a);return (state==1u||state==2u||state==5u) && start.Registry().Player(a).ActorState().current[77u]!=3u;
    }
    std::uint32_t CreateIterator(std::uint32_t a)override{Source(a);if(!enemies.empty()||cursor)throw std::logic_error("Player ready iterator active");enemies=start.StageEntry()->Stage();return iterator;}
    bool IteratorAtEnd(std::uint32_t i)override{if(i!=iterator)throw std::invalid_argument("Player ready iterator");return cursor>=enemies.size();}
    std::uint32_t IteratorCurrent(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Player ready iterator");return enemies[cursor];}
    bool ObjectCheckState3(std::uint32_t id)override{return start.Registry().Monster(id).HealthState()==3;}
    void IteratorNext(std::uint32_t i)override{if(IteratorAtEnd(i))throw std::out_of_range("Player ready iterator");++cursor;}
    void DestroyIterator(std::uint32_t i,std::uint32_t flags)override{if(i!=iterator||flags!=1u)throw std::invalid_argument("Player ready iterator cleanup");enemies.clear();cursor=0;}
    std::uint32_t InvokePropertySlot(std::uint32_t p,std::uint32_t slot,std::uint32_t a,std::uint32_t arg)override{
        Source(a);if(p!=property||slot!=4u||arg)throw std::invalid_argument("Player ready property call");
        auto& chain=skills.Property(a);return chain.AllowsAction(std::bit_cast<std::int32_t>(chain.ActorImage()))?1u:0u;
    }
};
ChapterCombatPlayerReady::ChapterCombatPlayerReady(pal4::portable::CombatStartOwner& s,pal4::portable::ChapterCombatSystemOwner& c,
    pal4::portable::CombatSkillExecution& k,pal4::portable::CombatActorStartMotion& m,pal4::portable::CombatJointEventOwner& j,
    pal4::NativeScriptEventRouter& r,Decoder d,AutoAction action):impl_(std::make_unique<Impl>(s,c,k,m,j,r,std::move(d),std::move(action))){}
ChapterCombatPlayerReady::~ChapterCombatPlayerReady()=default;
std::uint32_t ChapterCombatPlayerReady::ReadyActor()const noexcept{return impl_->ready;}
std::uint32_t ChapterCombatPlayerReady::ControlActor()const noexcept{return impl_->control;}
bool ChapterCombatPlayerReady::ControlStarted()const noexcept{return impl_->started;}
bool ChapterCombatPlayerReady::Uses(const pal4::portable::CombatStartOwner& s,const pal4::portable::ChapterCombatSystemOwner& c,
    const pal4::NativeScriptEventRouter& r)const noexcept{return &impl_->start==&s && &impl_->system==&c && &impl_->router==&r;}
void ChapterCombatPlayerReady::ResetControl(){if(impl_->busy)throw std::logic_error("Player ready reset during dispatch");impl_->started=false;impl_->ready=0;impl_->control=0;}
