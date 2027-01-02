#include "ui/game/ui_i18n.h"
#include "reward_session.h"
#include "reward_bridge.h"
#include "p0_bridge.h"
#include "dev_provider.h"
#include "party_bridge.h"
#include "core/mods/party_records.h"
#include "core/mods/reward_rules.h"
#include "core/resources/database_rules.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/report.h"
#include "core/combat/guest_source.h"
#include "core/scene/application_states.h"
#include "core/combat/combat_reward_record_layout.h"
#include "core/inventory/layer_ledger.h"
#include "core/session/game_session.h"
#include <algorithm>
#include <chrono>
#include <utility>

namespace pal4::mods {
namespace {
using namespace portable;
using awards::Doc;
using awards::need;
const records::Key rewardKey{"awards"};
const std::string account="award:projected";
constexpr auto baseline="rewards.1";
std::string newTicket(){
    static thread_local std::uint64_t serial{};
    return "win-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+"-"+std::to_string(++serial);
}
struct Policy {TextContent owner;Doc spec;};
Doc invoke(const Policy& p,const Doc& ctx){
    if(p.spec.contains("grant"))return p.spec.at("grant");
    const Doc request={{"op","service.json"},{"api","battle.rewards"},{"owner",p.owner.package},
        {"handler",p.spec.at("handler")},{"version","^1.0.0"},{"value",ctx}};
    auto reply=Doc::parse(DevRequest(request.dump()));
    need(!reply.contains("error") && reply.at("provider").get<std::string>()==p.owner.package &&
         reply.value("generation",p.owner.generation)==p.owner.generation,"reward provider retired");
    auto result=reply.at("result");
    need(result.dump().size()<=8192,"reward response too large");
    return result;
}
}

struct RewardSession::State {
    ChapterHost& host;
    LayerLedger& ledger;
    std::set<std::string>& active;
    std::uint64_t revision=contentRevision;
    RewardPort port;
    ManagedAward managed;
    LayerRegistry registry;
    std::string lock;
    std::map<std::string,Policy> policies;
    awards::Books books;
    awards::Totals totals;
    Doc ctx,managedContext;
    std::map<std::string,std::int64_t> db;
    std::map<int,unsigned> slots;
    bool ready{},changed{};
    State(ChapterHost& h,LayerLedger& l,std::set<std::string>& a):host(h),ledger(l),active(a){}
    ~State(){
        if(rewardPort==&port)rewardPort=nullptr;
        if(managedAward==&managed)managedAward=nullptr;
        ledger.Unmount(account);active.erase(account);
    }
    void budget(LayerLedger& next,const awards::Totals& projected)const{
        next.Unmount(account);
        if(projected.money){
            need(next.Commit(*host.inventory,{account,"sum",{},"pal4.base","prize",revision},
                 {projected.money,{}},active),"reward balance unavailable");
        }
    }
    void init(){
        auto bind=[&](const TextContent& content){
            registry[content.package]={content.author,1,[](std::string_view s){return s==baseline;},{}};
            lock=content.lock;
        };
        for(auto& [key,v]:SelectedContent("rules/rewards/")){
            bind(v);policies.emplace(v.package,Policy{v,Doc::parse(v.text)});
        }
        for(const auto& [key,v]:SelectedContent("rules/database/"))
            if(MonsterExperienceDeltas().contains(v.package))bind(v);
        if(registry.empty())return;
        auto mount=records::Mount(host.save_layers,registry,rewardKey);
        for(const auto& [id,binding]:registry){
            try{
                need(!mount.suspended.contains(id),"reward layer suspended");
                Doc rows=Doc::object();
                if(auto it=mount.active.find(id);it!=mount.active.end()){
                    const auto& bytes=it->second.payload;
                    rows=Doc::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
                }
                books[id]=std::move(rows);
                totals=awards::project(books);
            }catch(const std::exception& error){
                books.erase(id);
                host.trace<<"SAVE_LAYER_SUSPENDED package="<<id<<" namespace=awards reason="<<error.what()<<std::endl;
            }
        }
        active.insert(account);
        budget(ledger,totals);
        managed=[this](int rating,int turns,const std::vector<BattleUnit>& units){
            managedContext={{"mode","managed"},{"rating",rating},{"turns",turns},{"units",Doc::array()}};
            for(const auto& u:units)managedContext["units"].push_back({{"id",u.id},{"enemy",u.enemy},{"hp",u.hp},{"mp",u.mp}});
        };
        port.prepare=[this](CombatStartOwner& start,ChapterCombatReport& report){prepare(start,report);};
        port.stage=[this](const ChapterCombatReport& report){stage(report);};
        port.finish=[this]{
            if(!std::exchange(ready,false))return;
            // A bad extension can reject only the extension transaction, not
            // a real victory or its base rewards.
            try{settle();}catch(const std::exception& e){
                host.trace<<"rules.reward rollback reason="<<e.what()<<std::endl;
            }
        };
        port.growth=[this](std::uint32_t role){return growth(role);};
        rewardPort=&port;managedAward=&managed;
        trace("mount");
    }
    void prepare(CombatStartOwner& start,ChapterCombatReport& result){
        ready=false;slots.clear();db.clear();
        ctx=start.Roster().ManagedGuests() && managedContext.is_object()?std::move(managedContext):
            Doc{{"mode","native"},{"turns",0},{"rating",0}};
        managedContext=nullptr;
        ctx["temporary"]=start.Roster().TemporaryParty();
        ctx["score"]=static_cast<std::int32_t>(result.Word(4));ctx["rank"]=result.Word(8);
        ctx["enemies"]=Doc::array();ctx["participants"]=Doc::array();
        for(const auto& member:start.Roster().Players()){
            auto id=member.model->RoleId();
            if(member.source_index<4)slots[int(id)]=member.source_index;
            Doc who={{"role",id},{"hp",member.model->CurrentStat(7)},{"mp",member.model->CurrentStat(9)}};
            if(auto* g=member.model->Guest())who["guest"]=g->key;
            ctx["participants"].push_back(std::move(who));
        }
        std::int64_t base=result.Word(12);
        for(std::size_t i=0;i<start.Roster().Monsters().size();++i){
            const auto& monster=*start.Roster().Monsters().at(i);
            ctx["enemies"].push_back(monster.Id());
            if(MonsterExperienceDeltas().empty() || start.Roster().TemporaryParty())continue;
            auto state=start.ManagerEvents().ActionState(start.Roster().MonsterActor(i));
            if(state!=3 && state!=4)continue;
            for(const auto& [id,rows]:MonsterExperienceDeltas())if(auto it=rows.find(monster.Id());it!=rows.end()){
                base-=it->second;db[id]+=it->second;
            }
        }
        if(!db.empty())result.words[3]=static_cast<std::uint32_t>(std::clamp<std::int64_t>(base,0,INT32_MAX));
    }
    void stage(const ChapterCombatReport& prize){
        using R=pal4::CombatRewardRecordLayout;
        Doc xp=Doc::object();
        for(auto [id,slot]:slots){
            const auto offset=52u+slot*R::kBytes;
            if(prize.Word(offset+R::kActive))xp[std::to_string(id)]=prize.Word(offset+R::kGainedExperience);
        }
        ctx["base"]={{"money",prize.Word(0)},{"xp",xp}};
        ctx["drops"]=Doc::array();
        for(int t=0;t<2;++t)for(auto [item,count]:prize.items[t])
            ctx["drops"].push_back({{"item",item},{"count",count},{"bonus",t==1}});
        ready=true;
    }
    void settle(){
        need(revision==contentRevision && host.inventory,"generation changed");
        auto next=books;
        auto party=ActiveParty();
        std::set<std::string> changedOwners;
        const auto ticket=newTicket();
        bool items=false;
        for(auto& [id,rows]:next){
            Doc change=Doc::object();int priority=0;
            if(auto it=policies.find(id);it!=policies.end() && awards::matchesRule(it->second.spec,ctx)){
                change=invoke(it->second,ctx);
                priority=it->second.spec.value("priority",0);
            }
            auto effect=awards::parse(change);
            if(db.contains(id))change["experience"]=db.at(id)+effect.xp;
            if(change.empty())continue;
            effect=awards::parse(change);
            if(!effect.items.empty()){
                need(party.persistent().contains(id) && party.grant(id,ticket,effect.items),"private reward item rejected");
                items=true;
            }
            need(awards::append(rows,ticket,{{"base",ctx.at("base")},{"priority",priority},{"change",change}}),
                 "duplicate encounter");
            changedOwners.insert(id);
        }
        if(changedOwners.empty())return;
        auto projected=awards::project(next);
        auto funds=ledger;budget(funds,projected);
        records::Commit(host.save_layers,[&](SaveLayers& candidate){
            for(const auto& id:changedOwners){
                const auto text=next.at(id).dump();
                auto bytes=std::as_bytes(std::span(text));
                records::Put(candidate,registry,rewardKey,{id,registry.at(id).author,baseline,1,{},
                             std::vector<std::byte>(bytes.begin(),bytes.end())});
            }
            if(items)party_records::write(candidate,party,funds,lock);
            candidate.lock=lock;
        },[](SaveLayers&){});
        if(items)ActiveParty()=std::move(party);
        ledger=std::move(funds);books=std::move(next);totals=std::move(projected);
        changed=true;
        host.trace<<"rules.reward commit mode="<<ctx.at("mode").get<std::string>()<<" rating="<<ctx.at("rating")
                  <<" turns="<<ctx.at("turns")<<" owners="<<changedOwners.size()<<" items="<<items
                  <<" ticket="<<ticket<<" base="<<ctx.at("base").dump()<<std::endl;
    }
    int xp(const PlayerSlot& p)const{
        auto it=totals.xp.find(int(p.role.Number("ROLE_ID")));
        const auto raw=std::int64_t(p.progress.experience)+(it==totals.xp.end()?0:it->second);
        return int(std::clamp<std::int64_t>(raw,0,INT32_MAX));
    }
    int level(const PlayerSlot& p)const{
        if(xp(p)==p.progress.experience)return p.progress.level;
        const auto id=p.role.Number("ROLE_ID");
        unsigned best=99;
        const auto value=static_cast<unsigned>(xp(p));
        for(const auto& r:host.upgrades)if(r.role_id==id && r.experience>value && r.level<best)best=r.level;
        return int(best);
    }
    PartyBoost growth(std::uint32_t role)const{
        if(!totals.xp.contains(int(role)))return {};
        for(const auto& p:host.players.Slots())if(p.role.Number("ROLE_ID")==role){
            int target=level(p);
            if(target==p.progress.level)return {};
            const UpgradeRecord *from=nullptr,*to=nullptr;
            for(const auto& r:host.upgrades)if(r.role_id==role){
                if(int(r.level)==p.progress.level)from=&r;
                if(int(r.level)==target)to=&r;
            }
            if(from && to){
                auto d=[&](int i){
                    return int(std::clamp<std::int64_t>(std::int64_t(to->stats.core[i])-from->stats.core[i],-1000000,1000000));
                };
                return {d(3),d(4),d(5)};
            }
        }
        return {};
    }
    void trace(const char* why)const{
        const auto& first=host.players.Slots().front();
        const auto amount=host.inventory->Money();
        const auto projected=ledger.Project(*host.inventory,active).money;
        const auto add=growth(first.role.Number("ROLE_ID"));
        host.trace<<"rules.reward "<<why<<" baseXP="<<first.progress.experience<<" xp="<<xp(first)
                  <<" baseMoney="<<amount<<" money="<<projected<<" level="<<level(first)
                  <<" bonus="<<add.attack<<","<<add.defense<<","<<add.speed<<std::endl;
    }
};
RewardSession::RewardSession()=default;
RewardSession::~RewardSession()=default;
void RewardSession::mount(ChapterHost& host,LayerLedger& ledger,std::set<std::string>& active){
    state.reset();
    if(SelectedContent("rules/rewards/").empty() && MonsterExperienceDeltas().empty())return;
    auto next=std::make_unique<State>(host,ledger,active);
    next->init();state=std::move(next);
}
std::string RewardSession::summary()const{
    if(!state || state->books.empty())return {};
    std::string msg=portable::i18n::Trf("vkmod.reward.total",{std::to_string(state->ledger.Project(*state->host.inventory,state->active).money)});
    for(const auto& p:state->host.players.Slots())if(p.inventory_enabled){
        msg+="\n"+portable::i18n::Trf("vkmod.reward.actor",{p.name,std::to_string(state->level(p)),std::to_string(state->xp(p))});
    }
    return msg;
}
void RewardSession::observe(){
    if(state && state->changed && state->host.application_states &&
       state->host.application_states->CurrentStateId()==1u){
        state->changed=false;state->trace("return");
    }
}
}
