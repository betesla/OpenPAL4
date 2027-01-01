#include "core/combat/game_stats.h"
#include "core/session/interaction.h"
#include "core/combat/system_owner.h"
#include "core/combat/original_combat_data.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_game_event_handler.h"
#include "core/combat/combat_game_event_iterations.h"
#include <map>
#include <stdexcept>
namespace pal4::portable {
struct ChapterCombatGameStats::Impl final : ICombatGameEventHandlerRuntime,
    ICombatGameStatUpdateRuntime, ICombatGameEventIterationRuntime {
    ChapterCombatSystemOwner& system;
    NativeScriptEventRouter& router;
    std::array<std::uint32_t,155> image{};
    std::map<std::int32_t,std::array<std::uint32_t,32>> records;
    std::map<std::int32_t,std::uint32_t> record_addresses;
    std::map<std::uint32_t,std::uint32_t> score_payloads;
    ICombatGameEventIterationRuntime* actors{};
    std::uint32_t address{};
    unsigned depth{};
    bool closed{};
    Impl(ChapterCombatSystemOwner& s,const OriginalCombatData& data,NativeScriptEventRouter& r)
        :system(s),router(r),records(data.prizes) {
        if(!records.contains(0) || !records.contains(1))
            throw std::invalid_argument("CombatPrize requires original coefficient and limit records");
        if(system.ReadWord(system.Token()+416u))throw std::logic_error("Combat stats slot already owned");
        static const int score_domain{};
        router.ClaimTypedPayloadOwner(this,&score_domain);
        try {
            address=system.Memory().MapBorrowed(image);
            for(auto& [key,row]:records){
                const auto token=system.Memory().MapBorrowed(row);
                try{record_addresses.emplace(key,token);}catch(...){system.Memory().UnmapBorrowed(token);throw;}
            }
            (void)CombatGameEventHandler::Construct(address,*this);
            system.WriteWord(system.Token()+416u,address);
        } catch(...) {Unsubscribe();Unmap();router.ReleaseTypedPayloadOwner(this);throw;}
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
    void Live() const {if(closed)throw std::logic_error("Combat stats closed");}
    void Idle() const {Live();if(depth)throw std::logic_error("Combat stats dispatch in progress");}
    struct Scope {Impl& p;explicit Scope(Impl& v):p(v){++p.depth;}~Scope(){--p.depth;}};
    ICombatGameEventIterationRuntime& Actors() {
        if(!actors)throw std::logic_error("Combat stats require the real actor iteration owner");
        return *actors;
    }
    void Unmap(){for(auto [key,token]:record_addresses){(void)key;system.Memory().UnmapBorrowed(token);}record_addresses.clear();if(address){system.Memory().UnmapBorrowed(address);address=0;}}
    void Unsubscribe(){for(unsigned i=0;i<17u;++i){(void)router.Unsubscribe(image[i*2u]);image[i*2u]=image[i*2u+1u]=0;}}
    void Close(){if(closed)return;Idle();if(system.ReadWord(system.Token()+416u)!=address)throw std::logic_error("Combat stats slot ownership changed");Unsubscribe();system.WriteWord(system.Token()+416u,0);actors=nullptr;router.ReleaseTypedPayloadOwner(this);Unmap();closed=true;}
    std::uint32_t ReadWord(std::uint32_t a) override {
        if(address && a>=address && a-address<sizeof(image) && (a-address)%4u==0)return image[(a-address)/4u];
        for(const auto& [key,token]:record_addresses)if(a>=token && a-token<128u && (a-token)%4u==0)return records.at(key)[(a-token)/4u];
        return Actors().ReadWord(a);
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {
        if(!address || a<address || a-address>=sizeof(image) || (a-address)%4u)throw std::invalid_argument("Combat stats write outside owner");
        image[(a-address)/4u]=v;
    }
    std::uint32_t FindStatRecord(std::int32_t key) override {const auto i=record_addresses.find(key);return i==record_addresses.end()?0:i->second;}
    std::uint32_t GetGameDatabase() override {throw std::logic_error("Combat stats use the original typed catalog");}
    std::uint32_t GetCombatSystem() override {return system.Token();}
    bool IsCombatSystemInactive(std::uint32_t token) override {if(token!=system.Token())throw std::invalid_argument("foreign stats System");return system.ReadByte(token+516u)!=0;}
    std::uint32_t GetRouter() override {return 1;}
    std::uint32_t GetScriptEventRouter() override {return GetRouter();}
    void RemoveAll(std::uint32_t o) override {if(o!=address)throw std::invalid_argument("foreign stats owner");Unsubscribe();}
    std::uint32_t Register(std::uint32_t r,std::uint32_t mode,std::uint32_t descriptor,std::uint32_t o,std::uint32_t fn) override {
        if(r!=GetRouter() || o!=address)throw std::invalid_argument("foreign stats subscription");
        for(const auto& b:CombatScriptEventHandlers::Bindings())if(b.descriptor==descriptor && b.callback==fn && b.mode==mode)
            return router.Subscribe(router.Key(b.name),mode,[this,fn](std::uint32_t event){Invoke(fn,event);});
        throw std::invalid_argument("unknown stats subscription");
    }
    void Invoke(std::uint32_t fn,std::uint32_t event) {
        Live();Scope scope(*this);
        using Fn=std::uint32_t(*)(std::uint32_t,std::uint32_t,ICombatGameEventCallbackRuntime&);Fn f{};
        switch(fn){
        case 0x574600u:f=CombatGameEventCallbacks::OnEvent21;break;
        case 0x574650u:f=CombatGameEventCallbacks::OnEvent7;break;
        case 0x5746a0u:f=CombatGameEventCallbacks::OnEvent6;break;
        case 0x5746f0u:f=CombatGameEventCallbacks::OnEvent8;break;
        case 0x574740u:f=CombatGameEventCallbacks::OnFlee;break;
        case 0x574790u:f=CombatGameEventCallbacks::OnGuard;break;
        case 0x5747e0u:f=CombatGameEventCallbacks::OnDeath;break;
        case 0x574800u:f=CombatGameEventCallbacks::OnRoundStart;break;
        case 0x574830u:f=CombatGameEventCallbacks::OnBattleStart;break;
        case 0x574860u:f=CombatGameEventCallbacks::OnSpecial;break;
        case 0x574890u:f=CombatGameEventCallbacks::OnEscape;break;
        case 0x574b10u:f=CombatGameEventCallbacks::OnPlayerDeath;break;
        case 0x574b40u:f=CombatGameEventCallbacks::OnDodge;break;
        case 0x574b60u:f=CombatGameEventCallbacks::OnAttack;break;
        case 0x574b90u:f=CombatGameEventCallbacks::OnItemUse;break;
        case 0x5748c0u:(void)CombatGameEventIterations::OnMonsterFlee(address,*this);return;
        case 0x574970u:(void)CombatGameEventIterations::OnBattleEnd(address,*this);return;
        default:throw std::invalid_argument("unknown stats callback");}
        if(!event)throw std::invalid_argument("null stats actor event");
        (void)f(address,event,*this);
    }
    std::uint32_t ProcessScoreChanged(std::uint32_t r,std::uint32_t descriptor,std::uint32_t delta,std::uint32_t mode) override {
        if(r!=GetRouter() || descriptor!=0x8b8b50u || mode!=1u)throw std::invalid_argument("invalid score event route");
        const auto token=system.Memory().Allocate(4u);
        struct Retire {Impl& p;std::uint32_t token;~Retire(){p.score_payloads.erase(token);(void)p.system.Memory().Free(token);}} retire{*this,token};
        system.Memory().WriteDword(token,delta);score_payloads.emplace(token,delta);
        return router.DispatchTyped("score_changed",token,this);
    }
    std::uint32_t ActorFromFacet(std::uint32_t e) override {return Actors().ActorFromFacet(e);}
    std::uint32_t UpdateStat(std::uint32_t o,std::uint32_t stat,std::uint32_t increment) override {
        Live();if(o!=address || stat>=26u)throw std::invalid_argument("invalid stats index");Scope scope(*this);return CombatGameStats::Update(o,stat,increment,*this);
    }
    std::uint32_t GetActorManager() override {return Actors().GetActorManager();}
    std::uint32_t CreateIterator(std::uint32_t c) override {return Actors().CreateIterator(c);}
    std::uint32_t IteratorDone(std::uint32_t i) override {return Actors().IteratorDone(i);}
    std::uint32_t IteratorCurrent(std::uint32_t i) override {return Actors().IteratorCurrent(i);}
    void IteratorAdvance(std::uint32_t i) override {Actors().IteratorAdvance(i);}
    std::uint32_t DestroyIterator(std::uint32_t i,std::uint32_t flags) override {return Actors().DestroyIterator(i,flags);}
    std::uint32_t MonsterState(std::uint32_t a) override {return Actors().MonsterState(a);}
    std::uint32_t ActorProperty52(std::uint32_t a,std::uint32_t s) override {return Actors().ActorProperty52(a,s);}
    std::uint32_t ActorProperty48(std::uint32_t a,std::uint32_t s) override {return Actors().ActorProperty48(a,s);}
    std::uint32_t ActorMetric252(std::uint32_t a) override {return Actors().ActorMetric252(a);}
    std::int32_t AverageProperty4(std::uint32_t c) override {return Actors().AverageProperty4(c);}
};
ChapterCombatGameStats::ChapterCombatGameStats(ChapterCombatSystemOwner& s,const OriginalCombatData& data,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(s,data,r)){}
ChapterCombatGameStats::~ChapterCombatGameStats()=default;
void ChapterCombatGameStats::BindActors(ICombatGameEventIterationRuntime* actors){impl_->Idle();impl_->actors=actors;}
void ChapterCombatGameStats::Reset(){impl_->Idle();CombatGameStats::Initialize(impl_->address,*impl_);}
void ChapterCombatGameStats::Subscribe(){impl_->Idle();try{(void)CombatScriptEventHandlers::Initialize(impl_->address,*impl_);}catch(...){impl_->Unsubscribe();throw;}}
void ChapterCombatGameStats::Close(){impl_->Close();}
std::uint32_t ChapterCombatGameStats::Address()const noexcept{return impl_->closed?0:impl_->address;}
std::size_t ChapterCombatGameStats::SubscriptionCount()const {std::size_t n{};for(unsigned i=0;i<17;++i)n+=impl_->image[i*2u]!=0;return n;}
std::uint32_t ChapterCombatGameStats::Total(){impl_->Live();return CombatGameStats::CalculateTotal(impl_->address,*impl_);}
std::uint32_t ChapterCombatGameStats::Rank(std::int32_t score){
    impl_->Live();
    if(auto overrideRank=interaction::Fight::grade(this))return *overrideRank;
    return CombatGameStats::GetBattleRank(impl_->address,score,*impl_);
}
std::uint32_t ChapterCombatGameStats::UpdateStat(std::uint32_t s,std::uint32_t i){return impl_->UpdateStat(impl_->address,s,i);}
std::array<std::uint32_t,155> ChapterCombatGameStats::Snapshot()const {impl_->Live();return impl_->image;}
std::uint32_t ChapterCombatGameStats::ScoreDelta(std::uint32_t token)const {if(impl_->router.CurrentTypedPayloadOwner()!=impl_.get())throw std::logic_error("foreign score payload");return impl_->score_payloads.at(token);}
}
