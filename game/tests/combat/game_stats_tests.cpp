#include "core/combat/game_stats.h"
#include "core/combat/system_owner.h"
#include "core/combat/original_combat_data.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_game_event_iterations.h"
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
using namespace pal4;
using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void Reject(F&& f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Check(rejected,"expected lifecycle rejection");}
// The same protocol fixture as the native stats test. Actual battle rosters
// must supply this interface; this test does not turn the fixture into a host.
struct Actors final : ICombatGameEventIterationRuntime {
    std::map<std::uint32_t,std::uint32_t> words;
    unsigned advanced{},destroyed{};
    std::uint32_t ReadWord(std::uint32_t a)override{return words.at(a);}
    void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("foreign actor write");}
    std::uint32_t ActorFromFacet(std::uint32_t e)override{Check(e==0x1000,"stats event");return 0x2000;}
    std::uint32_t UpdateStat(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("use actual stats owner");}
    std::uint32_t GetActorManager()override{return 0x4000;}
    std::uint32_t CreateIterator(std::uint32_t c)override{Check(c==0x4020,"original collection");advanced=0;return 1;}
    std::uint32_t IteratorDone(std::uint32_t)override{return advanced;}
    std::uint32_t IteratorCurrent(std::uint32_t)override{return 0x2000;}
    void IteratorAdvance(std::uint32_t)override{++advanced;}
    std::uint32_t DestroyIterator(std::uint32_t,std::uint32_t flags)override{Check(flags==1,"original iterator cleanup");return ++destroyed;}
    std::uint32_t MonsterState(std::uint32_t)override{return 2;}
    std::uint32_t ActorProperty52(std::uint32_t,std::uint32_t)override{return 10;}
    std::uint32_t ActorProperty48(std::uint32_t,std::uint32_t)override{return 10;}
    std::uint32_t ActorMetric252(std::uint32_t)override{return 0;}
    std::int32_t AverageProperty4(std::uint32_t c)override{return c==0x4000?5:8;}
};
}
int main(int argc,char** argv)try{
    Check(argc==2,"expected original gamedata directory");
    const auto database=ReadOriginalDatabasePackage(argv[1]);const auto data=ReadOriginalCombatData(database);
    Check(data.prizes.size()==2 && data.prizes.contains(0) && data.prizes.contains(1),"original two CombatPrize records");
    const auto& coefficient=data.prizes.at(0);const auto& limit=data.prizes.at(1);
    Check(coefficient[2]==230 && coefficient[3]==180 && coefficient[4]==130 && coefficient[5]==80,"original independently recorded thresholds");
    ChapterCombatSystemOwner system;NativeScriptEventRouter router;
    const auto allocations=system.Memory().AllocationCount();
    OriginalCombatData missing;Reject([&]{ChapterCombatGameStats bad(system,missing,router);});
    Check(system.ReadWord(system.Token()+416)==0 && router.SubscriptionCount()==0,"failed stats must not publish");
    ChapterCombatGameStats stats(system,data,router);
    Check(system.ReadWord(system.Token()+416)==stats.Address() && stats.SubscriptionCount()==17 && router.SubscriptionCount()==17,"actual member and subscriptions");
    Reject([&]{ChapterCombatGameStats duplicate(system,data,router);});
    auto words=stats.Snapshot();
    for(unsigned i=0;i<26;++i)Check(words[(448+4*i)/4]==coefficient[6+i] && words[(344+4*i)/4]==limit[6+i],"source coefficient/limit layout");
    for(unsigned i=0;i<5;++i)Check(words[(600+4*i)/4]==coefficient[1+i],"source rank layout");
    std::uint32_t expired{},observed{};bool reject_close=false;
    const auto observer=router.Subscribe(router.Key("score_changed"),1,[&](std::uint32_t token){
        expired=token;observed=stats.ScoreDelta(token);
        if(reject_close)Reject([&]{stats.Close();});
    });
    for(unsigned i=0;i<26;++i){
        stats.Reset();observed=0;(void)stats.UpdateStat(i,1000000u);
        const auto delta=1000000u*coefficient[i+6];const auto bound=limit[i+6];
        const auto sd=static_cast<std::int32_t>(delta),sb=static_cast<std::int32_t>(bound);
        const auto score=((sd>0&&sd>sb)||(sd<=0&&sd<sb))?bound:delta;
        words=stats.Snapshot();Check(words[(136+4*i)/4]==score && words[(240+4*i)/4]==1 && observed==delta,"source score clamp/count/unclamped event");
        Reject([&]{(void)stats.ScoreDelta(expired);});
    }
    reject_close=true;stats.Reset();(void)stats.UpdateStat(0,1);reject_close=false;
    Reject([&]{(void)router.Dispatch("ae_joint_attack",0x1000);});
    Actors actors;actors.words[0x2000+804]=1;actors.words[0x2000+1192]=0;
    actors.words[0x1000+4]=0x3000;actors.words[0x3000+804]=1;actors.words[0x3000+1192]=1;
    stats.BindActors(&actors);stats.Reset();(void)router.Dispatch("ae_joint_attack",0x1000);
    // Original subscription table maps joint attack to 574800 (stat 1);
    // target accounting belongs to physical attack, 574600 (stat 21).
    words=stats.Snapshot();Check(words[(240+4*1)/4]==1 && words[(584+4)/4]==0,"original joint-attack callback mapping");
    (void)router.Dispatch("ae_physical_attack",0x1000);
    words=stats.Snapshot();Check(words[(240+4*21)/4]==1 && words[(584+4)/4]==1,"actual physical callback statistics and target index");
    const auto before_subs=router.SubscriptionCount();stats.Subscribe();Check(router.SubscriptionCount()==before_subs,"resubscribe must not leak");
    stats.Reset();Check(stats.Total()==coefficient[1],"reset original base score");
    Check(stats.Rank(231)==0 && stats.Rank(230)==1 && stats.Rank(180)==2 && stats.Rank(130)==3 && stats.Rank(80)==4,"strict rank boundaries");
    system.WriteByte(system.Token()+516,1);Check(stats.Rank(100000)==4,"canonical alternate state");
    stats.Close();Check(!stats.Address() && system.ReadWord(system.Token()+416)==0 && router.SubscriptionCount()==1,"close actual member and owned subscriptions");
    Check(system.Memory().AllocationCount()==allocations,"stats payload and images retired");
    (void)router.Unsubscribe(observer);
    std::cout<<"original CombatPrize stats/17 handlers, limits, score lifetime and member416 passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
