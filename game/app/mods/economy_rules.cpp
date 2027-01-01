#include "economy_rules.h"
#include "economy_rules_internal.h"
#include "core/inventory/inventory.h"
#include "core/saves/layer_namespaces.h"
#include "core/session/game_session.h"
#include <nlohmann/json.hpp>

namespace pal4::mods {
namespace economy {
using namespace portable;
using Json=nlohmann::json;
namespace {
void Require(bool value,const char* error){if(!value)throw std::invalid_argument(std::string("economy: ")+error);}
unsigned Positive(const Json& value,unsigned maximum){
    Require(value.is_number_unsigned() && value.get<std::uint64_t>()>0 && value.get<std::uint64_t>()<=maximum,
            "invalid numeric policy");
    return value.get<unsigned>();
}
std::string Id(const Json& value){
    auto name=value.get<std::string>();
    Require(!name.empty() && name.size()<=96 &&
            name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==name.npos,
            "invalid shop or quest");
    return name;
}

// Always re-open the current in-memory save, not a ledger captured before a
// load, scene change or branch. Publish one complete payload only after both
// validation and serialization. The base inventory is intentionally const.
struct Market {
    SaveLayers& save;
    TextContent owner;
    std::string shop,quest;
    LayerDelta welcome;
    LayerRegistry registry;
    std::set<std::string> active;
    Market(SaveLayers& layers,const TextContent& source,const Json& data)
        :save(layers),owner(source),shop(Id(data.at("shop"))),quest(Id(data.at("questAcceptance").at("entry"))),
         active{source.package}{
        const auto& action=data.at("questAcceptance");
        Require(data.at("format")==1 && data.size()==4 && action.size()==3,"malformed market");
        welcome.items[Positive(action.at("item"),INT32_MAX)]=Positive(action.at("count"),99);
        registry[owner.package]={owner.author,1,[](std::string_view v){return v=="market/1";},{}};
    }
    std::optional<LayerLedger> ReadLedger() const {
        if(save.world!="pal4.base")return {};
        auto mounted=records::Mount(save,registry,records::shop);
        if(mounted.suspended.contains(owner.package))return {};
        LayerLedger ledger;
        if(const auto it=mounted.active.find(owner.package);it!=mounted.active.end()){
            try{ledger.ImportLayer(owner.package,it->second.payload);}
            catch(const std::invalid_argument&){return {};}
            catch(const std::length_error&){return {};}
        }
        return ledger;
    }
    LayerProjection Project(const Inventory& base) const{
        if(auto ledger=ReadLedger())return ledger->Project(base,active);
        auto view=LayerLedger{}.Project(base,{});
        view.suspended.insert(owner.package);return view;
    }
    void Apply(const Inventory& base,const LayerDelta& delta,bool acceptance) const {
        auto existing=ReadLedger();
        if(!existing)throw std::runtime_error("economy: incompatible market layer");
        auto& ledger=*existing;
        const auto action=acceptance?"accept":"buy";
        const auto key=acceptance?"quest/"+shop+"/"+quest:"purchase/"+std::to_string(ledger.ReceiptCount(owner.package)+1);
        if(acceptance && ledger.HasReceipt(owner.package,key,save.world,action,delta))return;
        const auto before=ledger.Project(base,active);
        if(before.suspended.contains(owner.package))throw std::runtime_error("economy: dormant market");
        for(const auto& [id,count]:delta.items){
            const auto found=before.items.find(id);
            const auto held=found==before.items.end()?0:found->second;
            if(!base.HasDefinition(id) || count<=0 || held+count>99)
                throw std::runtime_error("economy: invalid item or insufficient capacity");
        }
        LayerContext context{owner.package,key,{},save.world,action,owner.generation};
        if(!ledger.Commit(base,context,delta,active))return;
        auto payload=ledger.ExportLayer(owner.package);
        if(payload.size()>(8u<<20))throw std::runtime_error("economy: oversized layer");
        std::string lock=owner.lock;
        records::Put(save,registry,records::shop,{owner.package,owner.author,"market/1",1,{},std::move(payload)});
        save.lock.swap(lock);
    }
};
}
std::optional<Plan> Active(){
    auto base=GetContent("economy/rules");
    auto market=GetContent("economy/replacement");
    if(!base){Require(!market,"market requires economy/rules");return {};}
    Require(base->package=="pal4.base","invalid base owner");
    if(market)Require(base->generation==market->generation && base->lock==market->lock &&
                      base->package!=market->package,"mixed generation or owner");
    return Plan{std::move(*base),std::move(market)};
}
TradePolicy Compile(const Plan& plan,SaveLayers& save){
    const auto data=Json::parse(plan.base.text);
    Require(data.at("format")==1 && data.size()==4,"invalid policy");
    TradePolicy rules;
    rules.saleDivisor=static_cast<std::int32_t>(Positive(data.at("saleDivisor"),INT32_MAX));
    rules.purchaseLimit=Positive(data.at("propertyPurchaseLimit"),99);
    rules.allowQuests=data.at("allowShopQuest").get<bool>();
    if(plan.market){
        const auto patch=Json::parse(plan.market->text);
        auto market=std::make_shared<Market>(save,*plan.market,patch);
        rules.shop=market->shop;
        rules.buyPercent=Positive(patch.at("propertyPricePercent"),100);
        rules.project=[market](const Inventory& base){return market->Project(base);};
        rules.purchase=[market](const Inventory& base,const LayerDelta& delta){market->Apply(base,delta,false);};
        rules.acceptQuest=[market](const Inventory& base,std::string_view quest){
            if(quest!=market->quest)return;
            // A dormant/mismatched layer or full stack must not block the
            // original quest. No receipt is written for an ungranted bonus.
            try{market->Apply(base,market->welcome,true);}
            catch(const std::runtime_error&){return;}
            catch(const std::invalid_argument&){return;}
        };
    }
    return rules;
}
}
EconomyRules::EconomyRules()=default;
EconomyRules::~EconomyRules()=default;
bool EconomyRules::Install(portable::ChapterHost& h){
    if(h.trade.View().visible)return false;
    const auto plan=economy::Active();
    if(!plan){current_.reset();return false;}
    current_=std::make_unique<portable::TradePolicyBinding>(h.trade,economy::Compile(*plan,h.save_layers));
    return true;
}
}
