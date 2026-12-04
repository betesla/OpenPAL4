#include "core/inventory/portable_trade.h"

#include "core/characters/player_equipment.h"
#include "core/inventory/equipment_inventory.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr auto kConfirmation = 0x2cu;
constexpr auto kInsufficientFunds = 45u;
constexpr auto kItemUnavailable = 0x104u;
constexpr auto kTradeCompleted = 0x108u;
constexpr auto kEquipment = 0u;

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

TradeCatalog ReadTradeCatalog(const OriginalTable& shops,const OriginalTable& goods,const EquipmentCatalog& equipment,const OriginalTable& properties,const ScriptGlobals& globals,std::string_view shop) {
    const auto shopId=Column(shops,"ID");
    if(std::none_of(shops.rows.begin(),shops.rows.end(),[&](const auto& row){return std::get<std::string>(row.at(shopId))==shop;}))
        throw std::runtime_error("original shop record missing");
    const auto propertyId=Column(properties,"ID"), propertyName=Column(properties,"PA_NAME"),
        propertyPrice=Column(properties,"PA_PRICE"), canDrop=Column(properties,"CANDROP");
    TradeCatalog catalog;
    std::vector<TradeProduct> propertyDefinitions;
    for (const auto& row : properties.rows) {
        TradeProduct item{std::get<std::uint32_t>(row.at(propertyId)), 1u,
            std::get<std::uint32_t>(row.at(propertyPrice)), std::get<std::string>(row.at(propertyName)), true};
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
        const auto progress=index>=0 && static_cast<std::size_t>(index)<globals.size()?globals[static_cast<std::size_t>(index)]:-1;
        const auto eligible=progress>=threshold;
        if(group==0u){const auto item=equipment.definitions.find(itemId);if(item==equipment.definitions.end())throw std::runtime_error("shop equipment definition missing");catalog.goods.push_back({itemId,group,std::get<std::uint32_t>(Field(item->second,"EA_PRICE")),std::get<std::string>(Field(item->second,"EA_NAME")),eligible});}
        else if(group==1u){const auto item=std::find_if(propertyDefinitions.begin(),propertyDefinitions.end(),[&](const auto& p){return p.id==itemId;});if(item==propertyDefinitions.end())throw std::runtime_error("shop property definition missing");auto copy=*item;copy.eligible=eligible;catalog.goods.push_back(std::move(copy));}
        else throw std::runtime_error("shop recipe trade is not bound");
    }
    return catalog;
}

void TradeOwner::Open(ScriptToken token,std::string shop,Inventory& inventory,EquipmentInventory& equipment,PlayerEquipment& players,TradeCatalog catalog,std::string quest) {
    if(view_.visible || waiting_)throw std::logic_error("trade already active");
    if(shop.empty())throw std::invalid_argument("empty shop id");
    if(&players.Stock()!=&equipment)throw std::logic_error("trade stock must belong to the active party");
    for(const auto& item:catalog.goods){if(item.category==0u && !equipment.Catalog().definitions.contains(item.id))throw std::runtime_error("invalid shop equipment");if(item.category==1u && !inventory.HasDefinition(item.id))throw std::runtime_error("invalid shop property");if(item.category>1u)throw std::runtime_error("unsupported shop category");}
    waiting_=token;inventory_=&inventory;equipment_=&equipment;players_=&players;goods_=std::move(catalog.goods);properties_=std::move(catalog.properties);quest_=std::move(quest);
    view_={};view_.visible=true;view_.shop=std::move(shop);view_.money=inventory.Money();view_.quest_visible=!quest_.empty();
    for(const auto& item:goods_)view_.categories[item.category]=true;
}
bool TradeOwner::RequestQuest(){if(!view_.visible || view_.list_visible || view_.prompt || quest_.empty())return false;auto request=quest_;Close();quest_request_=std::move(request);return true;}
std::optional<std::string> TradeOwner::TakeQuestRequest(){auto result=std::move(quest_request_);quest_request_.reset();return result;}

bool TradeOwner::SelectCategory(std::uint32_t category, bool buying) {
    if (!view_.visible || view_.list_visible || category > 1u || !view_.categories[category])
        return false;
    category_ = category;
    view_.category = category;
    view_.buying = buying;
    view_.list_visible = true;
    Refresh();
    return true;
}

void TradeOwner::Refresh() {
    std::vector<TradeRow> rows;
    if(view_.buying){
        for(const auto& item:goods_)if(item.category==category_ && item.eligible){
            const auto owned=category_==1u?inventory_->Count(item.id):0u;
            rows.push_back({item.id,0,item.price,item.name,0u,category_==1u && owned<99u?99u-owned:0u});
        }
    }else if(category_==kEquipment){
        for(const auto& instance:equipment_->Instances()){
            if(players_->IsEquipped(instance.sequence))continue;
            const auto price=std::bit_cast<std::int32_t>(std::get<std::uint32_t>(Field(instance.snapshot,"EA_PRICE")));
            rows.push_back({instance.definition,instance.sequence,std::bit_cast<std::uint32_t>(price/4),std::get<std::string>(Field(instance.snapshot,"EA_NAME")),0u,0u});
        }
    }else{
        for(const auto& record:inventory_->Records()){
            const auto item=std::find_if(properties_.begin(),properties_.end(),[&](const auto& p){return p.id==record.id;});
            if(item==properties_.end())continue; // Original sale page only includes CANDROP records.
            const auto price=std::bit_cast<std::int32_t>(item->price);
            rows.push_back({record.id,record.sequence,std::bit_cast<std::uint32_t>(price/4),item->name,0u,record.count});
        }
    }
    view_.rows=std::move(rows);view_.selected.reset();view_.money=inventory_->Money();view_.total_price=0;
}

bool TradeOwner::SelectRow(std::size_t index) {
    if (!view_.visible || !view_.list_visible || view_.prompt || index >= view_.rows.size())
        return false;
    view_.selected = index;
    if (category_ == kEquipment)
        view_.total_price = view_.rows[index].price;
    return true;
}

bool TradeOwner::SetQuantity(std::size_t row,std::uint32_t quantity) {
    if(!view_.visible || !view_.list_visible || category_!=1u || view_.prompt || row>=view_.rows.size() || quantity>view_.rows[row].max_quantity)return false;
    view_.rows[row].quantity=quantity;std::uint32_t total=0;
    for(const auto& item:view_.rows)total+=item.quantity*item.price;
    view_.total_price=total;return true;
}

bool TradeOwner::RequestConfirm() {
    if (!view_.visible || !view_.list_visible || view_.prompt) return false;
    if(category_==0u && !view_.selected)return false;
    if(category_==1u && std::none_of(view_.rows.begin(),view_.rows.end(),[](const auto& row){return row.quantity>0;})){view_.prompt=view_.buying?0x76u:0x77u;return true;}
    view_.prompt = kConfirmation;
    return true;
}

bool TradeOwner::Confirm(bool yes) {
    if (view_.prompt != kConfirmation || (category_==0u && !view_.selected))
        return false;
    view_.prompt.reset();
    if (!yes)
        return true;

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
    if (!view_.visible)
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
    view_ = {};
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
