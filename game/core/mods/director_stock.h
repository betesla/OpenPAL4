#pragma once
#include "core/mods/battle_director.h"
#include "core/mods/director_affinity.h"
#include "core/combat/original_combat_data.h"
#include "core/combat/combat_ai_catalog.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>

namespace pal4::mods::director {
using Record = portable::OriginalCombatRecord;
inline unsigned number(const Record& row,std::string_view field) {
    const auto* value=row.Find(field);
    if(value)if(const auto* n=std::get_if<std::uint32_t>(value))return *n;
    return 0;
}
inline std::string textField(const Record& row,std::string_view field) {
    const auto* v=row.Find(field);
    if(v)if(const auto* s=std::get_if<std::string>(v))return *s;
    return {};
}
inline float parameter(const Record& row,unsigned index) {
    if(auto v=row.Find("SKILL_PARAM_"+std::to_string(index)))
        if(auto x=std::get_if<float>(v);x && std::isfinite(*x))return *x;
    return 0.f;
}
// Author actions select costs by catalogue id. No caller-supplied delta or grant.
struct Charge { int money{}; std::map<unsigned,int> items; bool canSteal{}; };
struct Loot {unsigned id{},count{},coins{};};
struct Wallet {
    std::map<unsigned,int> owned,spent;
    std::map<unsigned,Charge> prices;
    std::map<unsigned,Loot> targets;
    std::set<unsigned> taken;
    int cash{},paid{};
    void checkOrder(const Json& req) {
        require(req.is_array() && req.size()==2,"expected payment and loot keys");
        const auto action=unsigned(integer(req.at(0),1,2147483647));
        const auto target=integer(req.at(1),-1,47);
        const auto it=prices.find(action);
        require(it!=prices.end(),"unknown battle price");
        const auto& cost=it->second;
        require(cost.money>=0 && cost.money<=cash-paid,"not enough battle money");
        for(auto [id,n]:cost.items)
            require(n>0 && owned.contains(id) && n<=owned.at(id)-(spent.contains(id)?spent.at(id):0),"not enough battle stock");
        if(target>=0){
            require(cost.canSteal && targets.contains(unsigned(target)) && !taken.contains(unsigned(target)),"unknown or repeated loot source");
            taken.insert(unsigned(target));
        }
        paid+=cost.money;
        for(auto [id,n]:cost.items)spent[id]+=n;
    }
    bool changed() const {return paid || !spent.empty() || !taken.empty();}
    void commit(portable::Inventory& inventory,bool victory) const {
        if(!changed())return;
        require(inventory.Money()==cash,"money changed during battle");
        for(auto [id,n]:spent){
            const auto before=inventory.Count(id);
            require(before==unsigned(owned.at(id)) && before>=unsigned(n),"battle stock changed");
            inventory.Remove(id,n);
            require(inventory.Count(id)==before-unsigned(n),"battle spend rejected");
        }
        if(paid)require(inventory.AdjustMoney(-paid)==cash-paid,"battle cost rejected");
        if(victory)for(auto i:taken){
            const auto item=targets.at(i);
            if(item.id && item.count){
                const auto before=inventory.Count(item.id);
                inventory.Add(item.id,int(item.count));
                require(inventory.Count(item.id)==before+item.count,"battle loot rejected");
            }
            if(item.coins){
                const auto before=inventory.Money();
                require(inventory.AdjustMoney(int(item.coins))==std::int64_t(before)+item.coins,"battle loot cash rejected");
            }
        }
    }
};

inline Json actionInfo(const portable::OriginalCombatData& data,unsigned id,const Record& row,bool magic) {
    const auto skill=number(row,"ATTACHED_SKILL");
    Json info={{"id",id},{"name",textField(row,"NAME")},{"target",number(row,"TARGET")},
               {"clip",textField(row,"ANIMATION")},{"type",number(row,"AI_CMD_TYPE")},{"skill",skill},
               {"mp",number(row,"CONSUMED_MP")},{"qi",number(row,"CONSUMED_RAGE")},{"magic",magic},
               {"need",number(row,"SKILL_DEPENDED")},{"equip",number(row,"NEED_PROP_ID")}};
    auto next=skill;
    for(int i=0;next && i<5;++i){
        auto it=data.skills.find(int(next));if(it==data.skills.end())break;
        const auto& r=it->second;
        const auto op=number(r,"FUNCTION");
        if(!i)info["passive"]=number(r,"TRIGER")==1;
        if(op==9117 || op==9116){
            info["scale"]=parameter(r,4);
            if(op==9116)info["school"]=parameter(r,5);
        }
        if(op==9118 || op==9100){
            if(parameter(r,4)==2)info["hp"]=parameter(r,5);
            if(parameter(r,4)==6)info["mpDelta"]=parameter(r,5);
        }
        next=number(r,"ATTACHED_SKILL");
    }
    return info;
}
inline void addInventory(Wallet& wallet,Json& frame,const portable::OriginalDatabaseCatalogs& db,
                         const portable::OriginalCombatData& data,const portable::Inventory* inventory) {
    Json goods=Json::array(),items=Json::object();
    if(inventory){
        wallet.cash=inventory->Money();
        const auto& table=db.property_table;
        auto index=std::find_if(table.fields.begin(),table.fields.end(),[](const auto& f){return f.name=="AI_CMD_TYPE";});
        if(index!=table.fields.end()){
            const auto col=std::size_t(index-table.fields.begin());
            for(const auto& row:table.rows){
                auto id=std::get<std::uint32_t>(row.at(0));
                if(!inventory->Count(id) || !db.properties.contains(id))continue;
                const auto& item=db.properties.at(id);
                if(item.category>2 || !item.attached_skill || !*item.attached_skill || !item.target_type ||
                   std::get<std::uint32_t>(row.at(col))>=6u)continue;
                require(id>0 && id<=2147483647 && goods.size()<192,"inventory menu budget");
                wallet.prices[id].items[id]=1;
                Json entry=Json::array({id,item.name,*item.target_type,*item.attached_skill});
                unsigned skill=*item.attached_skill;
                for(int depth=0;skill && depth<5;++depth){
                    auto it=data.skills.find(int(skill));if(it==data.skills.end())break;
                    const auto& r=it->second;
                    const auto op=number(r,"FUNCTION");
                    if(op==9100 || op==9118 || op==9116)
                        entry.push_back({op,parameter(r,4),parameter(r,5),parameter(r,7),parameter(r,8),number(r,"EXIST_TIME")});
                    if(op==9000 && parameter(r,2)>0 && parameter(r,2)<1000000)skill=unsigned(parameter(r,2));
                    else skill=number(r,"ATTACHED_SKILL");
                }
                goods.push_back(std::move(entry));
            }
        }
    }
    auto arts=Json::object();
    for(auto& u:frame.at("roster")){
        if(u.at("enemy").get<bool>())continue;
        for(const auto& k:u.at("arts")){
            const auto id=k.get<unsigned>();
            auto it=data.stunt.find(int(id));
            if(it==data.stunt.end() || arts.contains(std::to_string(id)))continue;
            const auto& r=it->second;
            require(!wallet.prices.contains(id),"ambiguous battle price");
            Charge cost;
            cost.money=int(number(r,"CONSUMED_MONEY"));
            require(cost.money>=0,"invalid coin price");
            for(unsigned slot=1;slot<=5;++slot){
                auto field="SCP_ID_"+std::to_string(slot);
                auto sku=number(r,field);
                if(!sku)continue;
                auto n=number(r,field+"_NUMBER");
                require(n>0 && n<=99999,"invalid material price");
                cost.items[sku]+=int(n);
            }
            auto entry=actionInfo(data,id,r,false);
            if(auto needed=number(r,"NEED_PROP_ID");needed && inventory && inventory->HasDefinition(needed))
                items[std::to_string(needed)]=inventory->Count(needed);
            if(auto found=data.skills.find(int(number(r,"ATTACHED_SKILL")));found!=data.skills.end())
                cost.canSteal=number(found->second,"FUNCTION")==9107;
            entry["money"]=cost.money;
            entry["cost"]=Json::array();
            for(auto [sku,n]:cost.items)entry["cost"].push_back({sku,n});
            arts[std::to_string(id)]=std::move(entry);
            wallet.prices[id]=std::move(cost);
        }
    }
    if(inventory)for(const auto& [key,cost]:wallet.prices)for(const auto& [sku,n]:cost.items){
        const auto count=inventory->Count(sku);
        require(count<=2147483647u,"inventory count overflow");
        wallet.owned[sku]=int(count);items[std::to_string(sku)]=count;
    }
    frame["classic"]=std::move(arts);frame["cash"]=wallet.cash;
    frame["goods"]=std::move(goods);frame["stock"]=std::move(items);
}
inline void addEnemy(Wallet& wallet,Json& row,std::size_t index,const Record& r,
                     const portable::OriginalCombatData& data,const portable::Inventory* stock) {
    row["ai"]=number(r,"AI_TYPE");
    row["race"]=number(r,"RACE");
    row["actions"]=Json::array();
    row["name"]=textField(r,"MA_NAME").empty()?row.at("name").get<std::string>():
                textField(r,"MA_NAME")+" "+std::to_string(index+1);
    // Match the five active candidates read by CombatAiActions.
    for(unsigned i=1;i<=5;++i){
        const auto id=number(r,"MONSTER_MAGIC_"+std::to_string(i));if(!id)continue;
        const auto magic=data.magic.contains(int(id));
        const auto& pool=magic?data.magic:data.stunt;
        auto it=pool.find(int(id));if(it==pool.end())continue;
        auto action=actionInfo(data,id,it->second,magic);
        if(!action.value("passive",false))row["actions"].push_back(std::move(action));
    }
    Loot entry{number(r,"CA_LOSABLE_PROPERTY"),number(r,"CA_THE_LOSABLE_NUMBER"),number(r,"CA_LOSABLE_MONEY")};
    if(stock && entry.count<=999 && entry.coins<=10000000 &&
       ((entry.id && entry.count && stock->HasDefinition(entry.id)) || (!entry.id && entry.coins))){
        wallet.targets[unsigned(index)]=entry;
        row["loot"]=true;
    }
}
inline void addAi(Json& frame,const portable::OriginalDatabaseCatalogs& db) {
    portable::CombatAiCatalog ai(db);
    Json rules=Json::object();
    for(const auto& row:frame.at("roster")){
        if(!row.contains("ai"))continue;
        auto type=row.at("ai").get<unsigned>();
        const auto key=std::to_string(type);
        if(rules.contains(key))continue;
        Json config=Json::array(),weights=Json::object();
        for(const auto& c:ai.Configs())if(c[0]==type)
            for(unsigned i=1;i<c.size();++i)config.push_back(std::bit_cast<float>(c[i]));
        for(const auto& c:ai.Properties())if(c[1]==type && c[2]<8 && c[3]<4){
            auto values=Json::array();
            for(unsigned i=4;i<c.size();++i)values.push_back(std::round(std::bit_cast<float>(c[i])*10000.)/10000.);
            weights[std::to_string(c[2]*4+c[3])]=std::move(values);
        }
        if(config.size()==13)rules[key]={{"config",std::move(config)},{"rates",std::move(weights)}};
    }
    frame["patterns"]=std::move(rules);
}
} // namespace pal4::mods::director
