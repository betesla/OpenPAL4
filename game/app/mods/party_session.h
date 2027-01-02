#pragma once
#include "ui/game/ui_i18n.h"
#include "party_bridge.h"
#include <bit>
#include "core/combat/guest_source.h"
#include "p0_bridge.h"
#include "core/inventory/layer_ledger.h"
#include "core/mods/party_records.h"
#include "core/session/game_session.h"
#include <nlohmann/json.hpp>
#include <cstdlib>

namespace pal4::mods {
// One game-thread binding per chapter. The shared application generation
// supplies definitions, never the state of another save/new game.
class PartySession {
    using J=nlohmann::json;
    using Host=portable::ChapterHost;
    using Ledger=portable::LayerLedger;
    using Active=std::set<std::string>;
    PartyPort port;
    PartyTradeHandler ui;
    Host* host{};
    Ledger* ledger{};
    Active* active{};
    std::uint64_t epoch{},saved{};
    std::string lock;
    std::set<std::string> accounts;
    std::function<void(portable::SaveLayers&)> publish;
    std::function<void()> published;
    std::function<int()> held;
    std::function<void(std::string)> notify;
    bool testing{},blocked{};
    int lastBalance{-1};
    void check()const{
        if(partyPort!=&port || !host || !host->game || !host->inventory ||
           epoch!=contentRevision || host->save_layers.world!="pal4.base")
            throw std::logic_error("party generation unavailable");
    }
    auto money()const{return ledger->Project(*host->inventory,*active);}
    void bindEquipment(Party& next,const portable::EquipmentCatalog& data){
        for(unsigned role=1;role<=4;++role){
            if(!next.needsEquipment(role))continue;
            constexpr const char* names[]{"ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT","ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT"};
            auto stock=std::make_shared<CompanionStock>();
            for(const auto& [id,item]:data.definitions){
                if(item.type>=data.classes.size() || !data.classes[item.type] || data.classes[item.type]>4 || item.skill)continue;
                CompanionGear entry;entry.slot=data.classes[item.type];
                for(const auto& field:item.fields){
                    if(field.name==names[role-1])entry.level=std::get<unsigned>(field.value);
                    if(field.name=="EA_NAME")entry.name=std::get<std::string>(field.value);
                }
                if(!entry.level || entry.level>99 || entry.name.empty())continue;
                entry.elements=item.stats.elements;
                entry.traits=CompanionTraits::copy(item.stats);
                bool valid=true;
                for(unsigned i=0;i<8;++i){
                    entry.core[i]=std::bit_cast<int>(item.stats.core[i]);
                    if(std::abs(double(entry.core[i]))>100000.)valid=false;
                }
                if(valid)stock->emplace(id,std::move(entry));
            }
            next.bindEquipment(role,std::move(stock));
        }
    }

    void detach()noexcept{
        if(partyPort==&port){partyPort=nullptr;partyEquipment=nullptr;
            portable::formation_detail::profile=nullptr;
            recruitment::accepts=nullptr;recruitment::use=nullptr;
            portable::formation_detail::gear=nullptr;portable::formation_detail::award=nullptr;}
        if(livePartyTrade==&ui)livePartyTrade=nullptr;
    }
    void commit(const Party& candidate,const Ledger& funds,bool durable){
        portable::records::Commit(host->save_layers,[&](auto& layers){
            party_records::write(layers,candidate,funds,lock);
        },[&](auto& layers){if(durable)publish(layers);});
        saved=candidate.revision();
    }
    void flush(){
        check();
        if(saved==ActiveParty().revision())return;
        commit(ActiveParty(),*ledger,false);
        host->trace<<"party checkpoint revision="<<saved<<std::endl;
    }
    std::string catalog(){
        check();
        auto doc=J::parse(ActiveParty().catalog(host->game_globals[0]));
        doc["balance"]=money().money-held();
        return doc.dump();
    }
    std::string trade(std::string_view package,std::string_view text){
        check();
        auto req=J::parse(text);
        if(req.at("op")=="list")return catalog();
        std::string owner(package);
        const auto alias=party_records::account(owner);
        const auto view=money();
        if(!active->contains(alias) || view.suspended.contains(alias))
            throw std::runtime_error("inactive party account");
        auto candidate=ActiveParty();
        auto tx=candidate.transact(owner,text,host->game_globals[0],view.money-held());
        if(tx.repeated)return J{{"duplicate",true},{"ticket",tx.ticket},{"balance",view.money-held()}}.dump();
        auto funds=*ledger;
        if(tx.amount && !funds.Commit(*host->inventory,{alias,tx.ticket,{},"pal4.base",tx.sku,epoch},
                                      {-tx.amount,{}},*active))throw std::runtime_error("party receipt mismatch");
        auto answer=J{{"duplicate",false},{"ticket",tx.ticket},{"amount",tx.amount},
                      {"balance",view.money-held()-tx.amount}}.dump();
        // From this point until publication the two candidates are private.
        // Neither the real inventory nor the pre-transaction save is edited.
        commit(candidate,funds,true);
        ActiveParty()=std::move(candidate);
        *ledger=std::move(funds);
        published();
        host->trace<<"party commit owner="<<owner<<" op="<<req.at("op")<<" result="<<answer
                   <<" base="<<host->inventory->Money()<<std::endl;
        return answer;
    }
    void show(const std::string& owner,std::string_view text){
        try{
            const auto result=J::parse(trade(owner,text));
            if(result.contains("offers")){
                std::string message=portable::i18n::Trf("vkmod.party.shop",{std::to_string(result.at("balance").get<int>())});
                for(const auto& row:result.at("offers"))if(row.at("owner")==owner && message.size()<600){
                    message+="\n"+portable::i18n::Trf("vkmod.party.offer",{row.at("name").get<std::string>(),
                        row.at("price").dump(),row.at("stock").dump(),row.at("owned").dump()});
                }
                notify(std::move(message));
            }else notify(portable::i18n::Trf("vkmod.bag.balance",{
                portable::i18n::Tr(result.at("duplicate").get<bool>()?"vkmod.party.duplicate":"vkmod.party.updated"),
                result.at("balance").dump()}));
        }catch(const std::exception& error){
            host->trace<<"party request rejected: "<<error.what()<<std::endl;
            notify(portable::i18n::Tr("vkmod.party.failed"));
            throw;
        }
    }
public:
    bool bound()const noexcept{return partyPort==&port && epoch==contentRevision;}
    ~PartySession(){detach();}
    void unmount(Ledger& old,Active& enabled){
        detach();
        for(const auto& alias:accounts){old.Unmount(alias);enabled.erase(alias);}
        accounts.clear();
    }
    void mount(Host& h,Ledger& funds,Active& enabled,bool test,
               std::function<void(portable::SaveLayers&)> writer,std::function<void()> completed,
               std::function<int()> reserve,std::function<void(std::string)> message){
        const auto& defaults=PartyDefaults();
        if(defaults.persistent().empty())return;
        testing=test;
        host=&h;ledger=&funds;active=&enabled;epoch=contentRevision;
        publish=std::move(writer);published=std::move(completed);held=std::move(reserve);notify=std::move(message);
        const auto sources=SelectedContent("party/");
        if(sources.empty())throw std::logic_error("party catalog missing");
        lock=sources.begin()->second.lock;
        auto next=defaults;
        next.beginChapter();
        bindEquipment(next,h.equipment_catalog);
        for(const auto& u:h.upgrades){
            const auto& c=u.stats.core;
            next.bindLevel(u.role_id,u.level,{u.experience,{int(c[0]),int(c[2]),int(c[3]),int(c[4]),int(c[5]),int(c[6]),int(c[7])}});
        }
        blocked=false;
        auto mounted=portable::records::Mount(h.save_layers,party_records::bindings(next),party_records::key);
        for(const auto& [owner,signer]:defaults.persistent()){
            const auto alias=party_records::account(owner);
            try{
                if(mounted.suspended.contains(owner))throw std::runtime_error(mounted.suspended.at(owner));
                if(auto found=mounted.active.find(owner);found!=mounted.active.end())
                    party_records::read(next,funds,found->second);
                enabled.insert(alias);accounts.insert(alias);
            }catch(const std::exception& error){
                next.suspend(owner);funds.Unmount(alias);enabled.erase(alias);
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<owner<<" namespace=party reason="<<error.what()<<std::endl;
            }
        }
        const auto view=money();
        for(const auto& [owner,signer]:defaults.persistent()){
            const auto alias=party_records::account(owner);
            if(view.suspended.contains(alias)){
                blocked=true;
                next.suspend(owner);enabled.erase(alias);funds.Unmount(alias);accounts.erase(alias);
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<owner<<" namespace=party reason=balance"<<std::endl;
            }
        }
        ActiveParty()=std::move(next);
        saved=ActiveParty().revision();
        port.flush=[this]{flush();};
        port.request=[this](auto owner,auto request){return trade(owner,request);};
        ui=[this](const auto& owner,auto request){show(owner,request);};
        partyPort=&port;livePartyTrade=&ui;
        portable::formation_detail::gear=&h.equipment_catalog;
        recruitment::accepts=[](unsigned id){return ActiveParty().invitation(id)!=nullptr;};
        recruitment::use=[](portable::ChapterHost& chapter,unsigned token,unsigned count){
                if(!partyPort || !partyPort->flush)return;
                auto& live=mods::ActiveParty();
                auto before=live;
                auto bag=chapter.inventory->CaptureSaveState();
                unsigned level=1;
                for(const auto& slot:chapter.players.Slots())if(slot.inventory_enabled)
                    level=std::max(level,static_cast<unsigned>(std::max(1,slot.progress.level)));
                try{
                    bool joined=live.invite(token,level);
                    if(joined){
                        chapter.inventory->Remove(token,1);
                        if(chapter.inventory->Count(token)+1!=count)
                            throw std::runtime_error("invitation debit rejected");
                    }
                    mods::CommitPartyProgress();
                    chapter.trace<<"companion invite item="<<token<<" level="<<level<<" joined="<<joined<<std::endl;
                }catch(const std::exception& e){
                    live=std::move(before);chapter.inventory->RestoreSaveState(bag);
                    chapter.trace<<"companion invitation failed "<<e.what()<<std::endl;
                }
        };
        portable::formation_detail::profile=[](const std::string& key){return ActiveParty().companion(key);};
        portable::formation_detail::award=[](const std::string& key,unsigned gain,unsigned rage){
            if(!ActiveParty().companion(key))return;
            ActiveParty().earn(key,gain,rage);CommitPartyProgress();
        };
        partyEquipment=[](std::uint32_t role){return ActiveParty().equipment(role);};
        lastBalance=h.inventory->Money();
        h.trace<<"party mounted accounts="<<accounts.size()<<" count="<<ActiveParty().scene().size()
               <<" balance="<<money().money<<" base="<<lastBalance<<std::endl;
        if(test)h.trace<<"party catalog="<<catalog()<<std::endl;
    }
    bool changedBalance(){
        if(!bound() || !host || !host->inventory || lastBalance==host->inventory->Money())return false;
        lastBalance=host->inventory->Money();
        if(blocked)return true;
        const auto view=money();
        return std::any_of(accounts.begin(),accounts.end(),[&](const auto& id){return view.suspended.contains(id);});
    }
    void observe(){
        if(partyPort!=&port || !host || epoch!=contentRevision || !host->game || !host->application_states ||
           !host->inventory || host->application_states->CurrentStateId()!=1u ||
           (host->game->Depth() && host->game->State()!=portable::ScriptState::finished))return;
        flush();
        if(!testing || !host->controller.State().enabled)return;
        testing=false;
        // Hidden player only. Exercise signed UI handlers, not direct edits or
        // test-only market commands. A real receipt is still required.
        const auto* input=std::getenv("PAL4_TEST_PARTY_UI");
        if(!input || !*input)return;
        auto steps=J::parse(input);
        if(!steps.is_array() || steps.size()>64)throw std::invalid_argument("invalid UI probe");
        for(const auto& step:steps){
            auto owner=step.at("owner").get<std::string>(),fn=step.at("handler").get<std::string>();
            if(!ActiveParty().persistent().contains(owner))throw std::invalid_argument("not a party owner");
            auto ok=InvokeUiAction(owner,fn,step.value("value",1));
            host->trace<<"party ui="<<fn<<" accepted="<<bool(ok)<<std::endl;
            if(bool(ok)!=step.value("ok",true))throw std::runtime_error("party UI receipt mismatch: "+fn);
        }
        flush();
        host->trace<<"party proof="<<catalog()<<std::endl;
    }
};
} // namespace pal4::mods
