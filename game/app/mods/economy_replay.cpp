#include "economy_rules.h"
#include "economy_rules_internal.h"
#include "core/characters/original_player_data.h"
#include "core/inventory/portable_trade.h"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace pal4::mods {
namespace {
using namespace portable;
using Json=nlohmann::json;
void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(std::string("economy replay: ")+reason);}
struct Scenario {
    const OriginalDatabaseCatalogs& data;
    const OriginalPlayerData& players;
    const std::unordered_map<std::string,OriginalTable>& shops;
    TradeCatalog Catalog(std::string_view shop,const ScriptGlobals& globals)const{
        return ReadTradeCatalog(shops.at("ShopProperty"),shops.at("Good"),players.equipment,
                                data.property_table,globals,shop,&data.prescription_table);
    }
    Json Run(const economy::Plan* plan)const{
        const bool market=plan && plan->market.has_value();
        SaveLayers save;
        Inventory base(data.properties);base.AdjustMoney(380);
        PlayerRoster roster;
        PlayerEquipment equipment(roster,players.equipment);
        TradeOwner shop;
        std::unique_ptr<TradePolicyBinding> binding;
        auto bind=[&]{
            if(plan)binding=std::make_unique<TradePolicyBinding>(shop,economy::Compile(*plan,save));
        };
        bind();
        const auto open=[&](unsigned sequence){
            shop.Open({3,sequence},"shop031",base,equipment.Stock(),equipment,
                      Catalog("shop031",ScriptGlobals{20600}),"Buiness_Q02_5003");
        };
        open(1);
        Require(shop.View().quest_visible && shop.SelectCategory(1,true),"shop quest missing");
        const auto& view=shop.View();
        Require(view.rows.size()==2 && view.rows[0].id==3012 && view.rows[1].id==3018 &&
                view.rows[0].max_quantity==99,"wrong original shop data");
        const auto unit=view.rows[0].price;
        Require(shop.SetQuantity(0,99) && shop.RequestConfirm() && shop.Confirm(true) &&
            view.prompt==45 && shop.DismissResult() && save.layers.empty() && base.Money()==380,
            "insufficient funds mutated inventory");
        Require(shop.SetQuantity(0,2) && shop.SetQuantity(1,1) && shop.RequestConfirm() &&
                shop.Confirm(true) && view.prompt==0x108 && shop.DismissResult(),"buy failed");
        const int money=view.money;
        Require(money==380-int(3*unit) && view.rows[0].max_quantity==97,"wrong post-purchase view");
        Require(shop.Cancel() && shop.RequestQuest() &&
            shop.TakeQuestRequest()==std::optional<std::string>{"Buiness_Q02_5003"} &&
            shop.TakeCompletion()==ScriptToken{3,1},"lost original quest continuation");
        Json result{{"unitPrice",unit},{"moneyAfterBuy",money},{"quest","Buiness_Q02_5003"}};
        if(market){
            const auto snapshot=base.CaptureSaveState();
            Require(snapshot.money==380 && snapshot.records.empty() && save.layers.size()==1,
                    "mod item or money serialized to base");
            // Rebind after a cold load. Only the opaque layer bytes, not the
            // previous callback or in-memory ledger, survive the boundary.
            const auto payload=save.layers.front().payload;
            binding.reset();
            open(2);
            Require(shop.SelectCategory(1,true) && view.money==380 && view.rows[0].price==15 &&
                    view.rows[0].max_quantity==99 && view.rows[1].max_quantity==99 &&
                    shop.Close() && shop.TakeCompletion()==ScriptToken{3,2},"disable exposed layer items");
            bind();
            open(3);
            Require(shop.SelectCategory(1,true) && view.money==money && view.rows[0].max_quantity==97 &&
                    view.rows[1].max_quantity==97,"purchase or quest reward missing");
            Require(shop.Cancel() && shop.RequestQuest() && shop.TakeQuestRequest() && shop.TakeCompletion() &&
                    save.layers.front().payload==payload,"quest acceptance repeated");
            base.AdjustMoney(-379);
            open(4);
            Require(shop.SelectCategory(1,true) && view.money==1 && !view.rows[0].max_quantity &&
                    shop.Close() && shop.TakeCompletion() && save.layers.front().payload==payload,
                    "unpayable layer not suspended");
            base.AdjustMoney(379);
            const auto projected=economy::Compile(*plan,save).project(base);
            Require(projected.items.at(3012)==2 && projected.items.at(3018)==2 && projected.money==money,
                    "reactivation lost award");
            const auto author=save.layers.front().author;
            save.layers.front().author="unrecognised";
            open(5);
            Require(shop.SelectCategory(1,true) && view.money==380 && !view.rows[0].max_quantity &&
                    shop.Cancel() && shop.RequestQuest() && shop.TakeQuestRequest() && shop.TakeCompletion() &&
                    save.layers.size()==1 && save.layers.front().payload==payload,"foreign ledger overwritten");
            save.layers.front().author=author;
            open(6);
            Require(shop.SelectCategory(1,true) && shop.SetQuantity(0,1) && shop.RequestConfirm(),"quote unavailable");
            bool refused=false;
            try{bind();}catch(const std::logic_error&){refused=true;}
            Require(refused && shop.Confirm(false) && shop.Close() && shop.TakeCompletion() &&
                    save.layers.front().payload==payload,"open quote not pinned or cancellation committed");
            result["projected3018"]=projected.items.at(3018);
            result["layerBytes"]=payload.size();
            result["owner"]=save.layers.front().package;
        }else{
            Require(base.Money()==335 && base.Count(3012)==2 && base.Count(3018)==1,"base purchase not retained");
            open(2);
            Require(shop.SelectCategory(1,false),"sale page unavailable");
            const auto row=std::find_if(view.rows.begin(),view.rows.end(),[](const auto& r){return r.id==3012;});
            Require(row!=view.rows.end() && row->price==3 && shop.SetQuantity(std::size_t(row-view.rows.begin()),2)
                    && shop.RequestConfirm() && shop.Confirm(true) && base.Money()==341 && !base.Count(3012)
                    && shop.Close() && shop.TakeCompletion() && save.layers.empty(),"wrong base sale result");
        }
        result["baseMoney"]=base.Money();result["base3018"]=base.Count(3018);
        return result;
    }
};
}

std::string ReplayEconomyRules(const std::filesystem::path& gameData){
    auto plan=economy::Active();
    Require(plan.has_value(),"missing economy/rules");
    const auto data=ReadOriginalDatabasePackage(gameData);
    const auto players=ReadOriginalPlayerData(data);
    const auto shops=ReadOriginalShopDatabasePackage(gameData);
    const Scenario scenario{data,players,shops};
    const auto eligible=[&](int state){
        ScriptGlobals globals{70900};globals[28]=2;globals[38]=state;
        const auto catalog=scenario.Catalog("shop025",globals);
        return std::any_of(catalog.goods.begin(),catalog.goods.end(),
                           [](const auto& p){return p.id==3142 && p.eligible;});
    };
    Require(!eligible(1) && eligible(2),"quest threshold broken");
    auto base=*plan;base.market.reset();
    const auto legacy=scenario.Run(nullptr);
    const auto official=scenario.Run(&base);
    const auto active=scenario.Run(&*plan);
    Require(legacy==official && (active!=official)==plan->market.has_value(),"wrong policy selected");
    return Json{{"baselineEqual",true},{"changed",active!=official},{"questUnlock",3142},
                {"legacy",legacy},{"official",official},{"active",active}}.dump();
}
}
