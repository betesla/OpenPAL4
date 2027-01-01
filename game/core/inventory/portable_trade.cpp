#include "core/inventory/portable_trade.h"
#include "core/inventory/trade_policy.h"

#include "core/characters/player_equipment.h"
#include "core/inventory/equipment_inventory.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <bit>
#include <map>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr auto kConfirmation = 0x2cu;
constexpr auto kInsufficientFunds = 45u;
constexpr auto kItemUnavailable = 0x104u;
constexpr auto kTradeCompleted = 0x108u;
constexpr auto kEquipment = 0u;
constexpr std::array<std::uint32_t,3> kPageCounts{7,4,3};
struct BoundPolicy {
    const TradePolicy* policy{};
    bool open{};
};
thread_local std::map<const TradeOwner*,BoundPolicy> bindings;
const TradePolicy& Policy(const TradeOwner* owner){
    static const TradePolicy legacy{};
    const auto it=bindings.find(owner);
    if(it==bindings.end())return legacy;
    if(!it->second.policy)throw std::logic_error("trade policy withdrawn during an open quote");
    return *it->second.policy;
}

std::int32_t ShopConditionValue(const ScriptGlobals& globals, std::int32_t index) {
    // The original Story pointer table contains MVar followed by 37 named
    // globals. It omits the ten maze globals, which occupy slots 1–10 here.
    constexpr std::int32_t mazeGlobals = 10;
    constexpr std::int32_t lastStoryIndex = 37;
    if (index < 0 || index > lastStoryIndex)
        return -1;
    const auto slot = index == 0 ? 0 : index + mazeGlobals;
    return globals[static_cast<std::size_t>(slot)];
}

std::size_t Column(const OriginalTable& table, std::string_view name) {
    const auto field = std::find_if(table.fields.begin(), table.fields.end(),
        [&](const auto& candidate) { return candidate.name == name; });
    if (field == table.fields.end())
        throw std::runtime_error("shop database field is missing: " + std::string(name));
    return static_cast<std::size_t>(field - table.fields.begin());
}

const RoleValue& Field(const EquipmentDefinition& item, std::string_view name) {
    const auto field = std::find_if(item.fields.begin(), item.fields.end(),
        [&](const auto& candidate) { return candidate.name == name; });
    if (field == item.fields.end())
        throw std::runtime_error("equipment trade field is missing: " + std::string(name));
    return field->value;
}
}

TradePolicyBinding::TradePolicyBinding(TradeOwner& owner,TradePolicy rules):
    owner_(&owner),rules_(std::make_shared<TradePolicy>(std::move(rules))){
    if(owner.View().visible)throw std::logic_error("cannot replace an open quote");
    if(rules_->saleDivisor<1 || !rules_->purchaseLimit || rules_->purchaseLimit>99 ||
       rules_->buyPercent<1 || rules_->buyPercent>100 ||
       (!rules_->shop.empty() && (!rules_->project || !rules_->purchase)))
        throw std::invalid_argument("invalid trade policy");
    bindings[owner_]={rules_.get(),false};
}
TradePolicyBinding::~TradePolicyBinding(){
    auto it=bindings.find(owner_);
    if(it==bindings.end() || it->second.policy!=rules_.get())return;
    if(it->second.open)it->second.policy=nullptr; // fail closed until Reset / Open
    else bindings.erase(it);
}
void TradeOwner::BindLayers(LayerLedger* ledger,std::function<LayerContext()> context,
                            std::function<std::set<std::string>()> active) {
    if(view_.visible || waiting_)throw std::logic_error("cannot rebind active trade");
    if(ledger && (!context || !active))throw std::invalid_argument("layer host callbacks required");
    layers_=ledger;layer_context_=std::move(context);active_layers_=std::move(active);
}

TradeCatalog ReadTradeCatalog(const OriginalTable& shops,const OriginalTable& goods,const EquipmentCatalog& equipment,const OriginalTable& properties,const ScriptGlobals& globals,std::string_view shop,const OriginalTable* prescriptions) {
    const auto shopId=Column(shops,"ID"),shopType=Column(shops,"TYPE");
    const auto shopRow=std::find_if(shops.rows.begin(),shops.rows.end(),[&](const auto& row){return std::get<std::string>(row.at(shopId))==shop;});
    if(shopRow==shops.rows.end())
        throw std::runtime_error("original shop record missing");
    const auto propertyId=Column(properties,"ID"), propertyName=Column(properties,"PA_NAME"), propertyType=Column(properties,"TYPE"),
        propertyPrice=Column(properties,"PA_PRICE"), canDrop=Column(properties,"CANDROP");
    TradeCatalog catalog;
    catalog.has_foundry=std::get<std::uint32_t>(shopRow->at(shopType))==0u;
    std::vector<TradeProduct> propertyDefinitions;
    for (const auto& row : properties.rows) {
        TradeProduct item{std::get<std::uint32_t>(row.at(propertyId)), 1u,
            std::get<std::uint32_t>(row.at(propertyPrice)), std::get<std::string>(row.at(propertyName)),
            true, std::get<std::uint32_t>(row.at(propertyType))};
        if (std::get<std::uint32_t>(row.at(canDrop)) != 0u)
            catalog.properties.push_back(item);
        propertyDefinitions.push_back(std::move(item));
    }
    const auto owner=Column(goods,"SHOP_ID"),id=Column(goods,"GOODS_ID"),type=Column(goods,"GOODS_TYPE"),condition=Column(goods,"OPEN_CONDITION"),minimum=Column(goods,"OPEN_NUM");
    for(const auto& row:goods.rows){
        if(std::get<std::string>(row.at(owner))!=shop)continue;
        const auto group=std::get<std::uint32_t>(row.at(type)),itemId=std::get<std::uint32_t>(row.at(id));
        const auto index=std::bit_cast<std::int32_t>(std::get<std::uint32_t>(row.at(condition)));
        const auto threshold=std::bit_cast<std::int32_t>(std::get<std::uint32_t>(row.at(minimum)));
        const auto progress=ShopConditionValue(globals,index);
        const auto eligible=progress>=threshold;
        if(group==0u){const auto item=equipment.definitions.find(itemId);if(item==equipment.definitions.end())throw std::runtime_error("shop equipment definition missing");catalog.goods.push_back({itemId,group,std::get<std::uint32_t>(Field(item->second,"EA_PRICE")),std::get<std::string>(Field(item->second,"EA_NAME")),eligible,item->second.type});}
        else if(group==1u){const auto item=std::find_if(propertyDefinitions.begin(),propertyDefinitions.end(),[&](const auto& p){return p.id==itemId;});if(item==propertyDefinitions.end())throw std::runtime_error("shop property definition missing");auto copy=*item;copy.eligible=eligible;catalog.goods.push_back(std::move(copy));}
        else if(group==2u){if(!prescriptions)throw std::runtime_error("shop prescription database is not bound");
            const auto idcol=Column(*prescriptions,"ID"),namecol=Column(*prescriptions,"PRA_NAME"),pricecol=Column(*prescriptions,"PRA_PRICE"),typecol=Column(*prescriptions,"TYPE");
            const auto recipe=std::find_if(prescriptions->rows.begin(),prescriptions->rows.end(),[&](const auto& r){return std::get<std::uint32_t>(r.at(idcol))==itemId;});
            if(recipe==prescriptions->rows.end())throw std::runtime_error("shop prescription definition missing");
            const auto recipe_type=std::get<std::uint32_t>(recipe->at(typecol));if(recipe_type>=3u)throw std::runtime_error("invalid prescription category");
            const auto product=recipe_type==0u?std::get<std::uint32_t>(recipe->at(Column(*prescriptions,"PRA_PRODUCT_ID"))):0u;
            const auto requirement=recipe_type==0u?0:std::bit_cast<std::int32_t>(std::get<std::uint32_t>(
                recipe->at(Column(*prescriptions,recipe_type==1u?"PRA_NEED_POTENTIAL":"PRA_NEED_MAGIC"))));
            catalog.goods.push_back({itemId,group,std::get<std::uint32_t>(recipe->at(pricecol)),std::get<std::string>(recipe->at(namecol)),eligible,recipe_type,product,requirement});}
        else throw std::runtime_error("invalid shop goods category");
    }
    return catalog;
}

void TradeOwner::Open(ScriptToken token,std::string shop,Inventory& inventory,EquipmentInventory& equipment,PlayerEquipment& players,TradeCatalog catalog,std::string quest) {
    if(view_.visible || waiting_)throw std::logic_error("trade already active");
    if(shop.empty())throw std::invalid_argument("empty shop id");
    if(&players.Stock()!=&equipment)throw std::logic_error("trade stock must belong to the active party");
    for(auto& item:catalog.goods){if(item.category==0u){const auto it=equipment.Catalog().definitions.find(item.id);if(it==equipment.Catalog().definitions.end())throw std::runtime_error("invalid shop equipment");item.subtype=it->second.type;}if(item.category==1u && !inventory.HasDefinition(item.id))throw std::runtime_error("invalid shop property");if(item.category>2u || (item.category==2u && item.subtype>=3u))throw std::runtime_error("unsupported shop category");}
    if(auto it=bindings.find(this);it!=bindings.end()){
        if(!it->second.policy)bindings.erase(it);
        else it->second.open=true;
    }
    if(!Policy(this).allowQuests)quest.clear();
    waiting_=token;inventory_=&inventory;equipment_=&equipment;players_=&players;goods_=std::move(catalog.goods);properties_=std::move(catalog.properties);quest_=std::move(quest);
    view_={};view_.visible=true;view_.shop=std::move(shop);view_.money=inventory.Money();view_.quest_visible=!quest_.empty();
    view_.foundry_available=catalog.has_foundry;
    for(const auto& item:goods_)view_.categories[item.category]=true;
}
bool TradeOwner::OpenCatalog(std::string name,Inventory& inventory,PlayerEquipment& party,TradeCatalog catalog,
                             unsigned category,bool buying){
    if(view_.visible || waiting_ || category>2 || (!buying && category==2))return false;
    Open({},std::move(name),inventory,party.Stock(),party,std::move(catalog),{});
    waiting_.reset();
    try {
        if(!buying)view_.categories[category]=true;
        if(SelectCategory(category,buying) && !view_.rows.empty())return true;
    }catch(...){Reset();throw;}
    Reset();return false;
}
bool TradeOwner::RequestQuest(){
    if(!view_.visible || foundry_active_ || view_.list_visible || view_.prompt || quest_.empty())return false;
    auto request=quest_;
    const auto& policy=Policy(this);
    if(!layers_ && view_.shop==policy.shop && policy.acceptQuest)policy.acceptQuest(*inventory_,request);
    Close();quest_request_=std::move(request);return true;
}
std::optional<std::string> TradeOwner::TakeQuestRequest(){auto result=std::move(quest_request_);quest_request_.reset();return result;}

bool TradeOwner::EnterFoundry(bool permitted) {
    if(layers_ || !permitted || !view_.visible || !view_.foundry_available || foundry_active_ || view_.list_visible || view_.prompt)
        return false;
    foundry_active_=true;
    return true;
}

bool TradeOwner::LeaveFoundry() noexcept {
    if(!foundry_active_)return false;
    foundry_active_=false;
    view_.money=inventory_->Money();
    return true;
}

bool TradeOwner::SelectCategory(std::uint32_t category, bool buying) {
    if (!view_.visible || foundry_active_ || view_.list_visible || category > 2u || (category==2u && !buying) || !view_.categories[category])
        return false;
    category_ = category;
    view_.category = category;
    view_.buying = buying;
    view_.list_visible = true;
    view_.page = 0;
    Refresh();
    return true;
}

bool TradeOwner::ChangePage(bool forward) {
    if (!view_.list_visible || view_.prompt || !view_.multiple_pages)
        return false;
    const auto count=kPageCounts[category_];
    view_.page=(view_.page+(forward?1u:count-1u))%count;
    Refresh(forward);
    return true;
}

void TradeOwner::Refresh(bool forward) {
    std::vector<TradeRow> rows;
    const auto& policy=Policy(this);
    const bool market=!layers_ && view_.buying && category_==1u && policy.shop==view_.shop;
    const auto layered=layers_?std::optional(layers_->Project(*inventory_,active_layers_())):
        (market?std::optional(policy.project(*inventory_)):std::nullopt);
    if(view_.buying){
        for(const auto& item:goods_)if(item.category==category_ && item.eligible){
            std::uint32_t owned=category_==1u?inventory_->Count(item.id):0u;
            if(category_==1u && layered){const auto it=layered->items.find(item.id);owned=it==layered->items.end()?0u:static_cast<std::uint32_t>(it->second);}
            const auto price=market?std::uint32_t((std::uint64_t(item.price)*policy.buyPercent+99u)/100u):item.price;
            const auto limit=market && !layered->suspended.empty()?0u:policy.purchaseLimit;
            rows.push_back({item.id,0,price,item.name,0u,category_==1u && owned<limit?limit-owned:0u,item.subtype,item.product_id,item.requirement});
        }
    }else if(category_==kEquipment){
        for(const auto& instance:equipment_->Instances()){
            if(players_->IsEquipped(instance.sequence))continue;
            const auto price=std::bit_cast<std::int32_t>(std::get<std::uint32_t>(Field(instance.snapshot,"EA_PRICE")));
            rows.push_back({instance.definition,instance.sequence,std::bit_cast<std::uint32_t>(price/policy.saleDivisor),std::get<std::string>(Field(instance.snapshot,"EA_NAME")),0u,0u,instance.snapshot.type});
        }
    }else{
        for(const auto& record:inventory_->Records()){
            const auto item=std::find_if(properties_.begin(),properties_.end(),[&](const auto& p){return p.id==record.id;});
            if(item==properties_.end())continue; // Original sale page only includes CANDROP records.
            const auto price=std::bit_cast<std::int32_t>(item->price);
            rows.push_back({record.id,record.sequence,std::bit_cast<std::uint32_t>(price/policy.saleDivisor),item->name,0u,record.count,record.category});
        }
    }
    const auto count=kPageCounts[category_];
    std::array<bool,7> populated{};
    for (const auto& row:rows) {
        if (row.subtype<count)
            populated[row.subtype]=true;
    }
    const auto available=std::count(populated.begin(),populated.end(),true);
    view_.multiple_pages=available>1;
    if (available==0) {
        view_.page=0;
    } else {
        const auto step=forward?1u:count-1u;
        while (!populated[view_.page])
            view_.page=(view_.page+step)%count;
    }
    std::erase_if(rows,[this](const TradeRow& row){return row.subtype!=view_.page;});
    view_.rows=std::move(rows);view_.selected.reset();view_.money=layered?static_cast<std::int32_t>(layered->money):inventory_->Money();view_.total_price=0;
}

bool TradeOwner::SelectRow(std::size_t index) {
    if (!view_.visible || !view_.list_visible || view_.prompt || index >= view_.rows.size())
        return false;
    view_.selected = index;
    if (category_ == kEquipment || category_ == 2u)
        view_.total_price = view_.rows[index].price;
    return true;
}

bool TradeOwner::SetQuantity(std::size_t row,std::uint32_t quantity) {
    if(!view_.visible || !view_.list_visible || category_!=1u || view_.prompt || row>=view_.rows.size() || quantity>view_.rows[row].max_quantity)return false;
    if(!waiting_){
        std::uint64_t remaining=INT32_MAX;
        for(std::size_t i=0;i<view_.rows.size();++i){
            const auto& item=view_.rows[i];
            auto cost=std::uint64_t(i==row?quantity:item.quantity)*item.price;
            if(cost>remaining)return false;
            remaining-=cost;
        }
    }
    view_.rows[row].quantity=quantity;std::uint32_t total=0;
    for(const auto& item:view_.rows)total+=item.quantity*item.price;
    view_.total_price=total;return true;
}

bool TradeOwner::RequestConfirm() {
    if (!view_.visible || !view_.list_visible || view_.prompt) return false;
    if((category_==0u || category_==2u) && !view_.selected)return false;
    if(category_==2u){const auto& row=view_.rows[*view_.selected];if(inventory_->HasPrescription(row.subtype,row.id)){view_.prompt=0xcbu;return true;}}
    if(category_==1u && std::none_of(view_.rows.begin(),view_.rows.end(),[](const auto& row){return row.quantity>0;})){view_.prompt=view_.buying?0x76u:0x77u;return true;}
    view_.prompt = kConfirmation;
    return true;
}

bool TradeOwner::Confirm(bool yes) {
    if (view_.prompt != kConfirmation || ((category_==0u || category_==2u) && !view_.selected))
        return false;
    view_.prompt.reset();
    if (!yes)
        return true;

    if(!waiting_ && !view_.buying){
        const auto gain=category_==1u?view_.total_price:view_.rows.at(*view_.selected).price;
        if(gain>INT32_MAX || std::int64_t(inventory_->Money())+gain>INT32_MAX){
            view_.prompt=kItemUnavailable;return true;
        }
    }

    const auto& policy=Policy(this);
    if(layers_ || (category_==1u && view_.buying && policy.shop==view_.shop)){
        // Only ordinary property purchases are currently connected. Do not
        // silently leak equipment, recipes or sales into the base inventory.
        if(category_!=1u || !view_.buying){view_.prompt=kItemUnavailable;return true;}
        LayerDelta delta;
        for(const auto& row:view_.rows){
            if(!row.quantity)continue;
            const auto cost=std::uint64_t(row.quantity)*row.price;
            if(cost>std::uint64_t(INT32_MAX) || delta.money<INT32_MIN+static_cast<std::int64_t>(cost)){
                view_.prompt=kInsufficientFunds;return true;
            }
            delta.money-=static_cast<std::int64_t>(cost);
            delta.items[row.id]+=row.quantity;
        }
        try {
            if(layers_)(void)layers_->Commit(*inventory_,layer_context_(),delta,active_layers_());
            else policy.purchase(*inventory_,delta);
            Refresh();
            view_.prompt=kTradeCompleted;
        } catch(const std::runtime_error&) {view_.prompt=kInsufficientFunds;}
        return true;
    }

    if(category_==2u){const auto row=view_.rows.at(*view_.selected);
        if(inventory_->Money()<0 || static_cast<std::uint32_t>(inventory_->Money())<row.price){view_.prompt=kInsufficientFunds;return true;}
        inventory_->AdjustMoney(-static_cast<std::int32_t>(row.price));inventory_->LearnPrescription(row.subtype,row.id);Refresh();view_.prompt=kTradeCompleted;return true;}
    if(category_==1u){
        std::uint32_t total=0;std::uint32_t result=kTradeCompleted;bool missingEntry=false;
        for(const auto& row:view_.rows){if(!row.quantity)continue;total+=row.quantity*row.price;
            if(view_.buying && inventory_->Money()<std::bit_cast<std::int32_t>(total)){result=kInsufficientFunds;break;}
            if(!view_.buying){const auto entry=inventory_->FindSequence(row.sequence);
                if(!entry || entry->id!=row.id){missingEntry=true;break;}
                if(entry->count<row.quantity){result=46u;break;}}}
        if(result==kTradeCompleted && !missingEntry){for(const auto& row:view_.rows){if(!row.quantity)continue;
            const auto amount=static_cast<std::int32_t>(row.quantity),price=std::bit_cast<std::int32_t>(row.quantity*row.price);
            if(view_.buying){inventory_->AdjustMoney(std::bit_cast<std::int32_t>(0u-std::bit_cast<std::uint32_t>(price)));inventory_->Add(row.id,amount);}else{inventory_->AdjustMoney(price);inventory_->Remove(row.id,amount);}}}
        Refresh();view_.prompt=result;return true;
    }
    const auto row = view_.rows.at(*view_.selected);
    auto result = kTradeCompleted;
    const auto price = std::bit_cast<std::int32_t>(row.price);
    if (view_.buying) {
        if (price < 0 || inventory_->Money() < price) {
            result = kInsufficientFunds;
        } else if (!players_->Acquire(row.id)) {
            result = kItemUnavailable;
        } else {
            inventory_->AdjustMoney(-price);
        }
    } else if (!players_->RemoveUnequipped(row.sequence)) {
        result = kItemUnavailable;
    } else {
        inventory_->AdjustMoney(price);
    }
    Refresh();
    view_.prompt = result;
    return true;
}

bool TradeOwner::DismissResult() {
    if (!view_.prompt || *view_.prompt == kConfirmation)
        return false;
    view_.prompt.reset();
    return true;
}

bool TradeOwner::Cancel() {
    if (!view_.visible || foundry_active_)
        return false;
    if (view_.prompt) {
        view_.prompt.reset();
        return true;
    }
    if (view_.list_visible) {
        view_.list_visible = false;
        view_.rows.clear();
        view_.selected.reset();
        return true;
    }
    return Close();
}

bool TradeOwner::Close() {
    if (!view_.visible)
        return false;
    const auto token = waiting_;
    auto questRequest=std::move(quest_request_);
    Reset();
    waiting_ = token;
    quest_request_=std::move(questRequest);
    return true;
}

bool TradeOwner::CancelWait(ScriptToken token) {
    if (!waiting_ || *waiting_ != token)
        return false;
    Reset();
    return true;
}

void TradeOwner::Reset() noexcept {
    if(auto it=bindings.find(this);it!=bindings.end()){
        if(!it->second.policy)bindings.erase(it);
        else it->second.open=false;
    }
    view_ = {};
    foundry_active_ = false;
    waiting_.reset();
    inventory_ = nullptr;
    equipment_ = nullptr;
    players_ = nullptr;
    goods_.clear();
    properties_.clear();
    quest_.clear();
    quest_request_.reset();
}

std::optional<ScriptToken> TradeOwner::TakeCompletion() {
    if (view_.visible)
        return {};
    const auto token = waiting_;
    waiting_.reset();
    return token;
}
}
