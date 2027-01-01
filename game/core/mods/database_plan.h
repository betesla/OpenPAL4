#pragma once
#include "core/resources/database_rules.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <set>
#include <utility>

namespace pal4::mods::db {
using Json=nlohmann::json;
struct Schema {
    std::string_view table,key;
    std::vector<std::pair<std::uint32_t,std::uint32_t>> ids;
    std::string_view integers,texts,reals;
    bool occupied(std::uint32_t id)const{
        for(auto [a,b]:ids)if(id>=a && id<=b)return true;
        return false;
    }
    int type(const std::string& field)const{
        if(field.empty() || field.size()>96 || field.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos)return 0;
        auto has=[&](std::string_view list){
            auto word=field+" ";
            return list.starts_with(word) || list.find(" "+word)!=list.npos;
        };
        return has(integers)?1:has(texts)?2:has(reals)?3:0;
    }
};
inline const Schema& schema(const std::string& name){
    static const Schema tables[]={
#include "database_schema.inc"
#include "database_schema_v2.inc"
        {"ShopProperty","ID",{{1,39}},"TYPE ","NAME POSITION "," "},
    };
    for(auto& s:tables)if(s.table==name)return s;
    throw std::invalid_argument("unknown database table: "+name);
}
inline void require(bool ok,const std::string& message){
    if(!ok)throw std::invalid_argument(message);
}
inline std::uint32_t number(const Json& v,bool id=false){
    require(v.is_number_integer(),"expected integer");
    if(v.is_number_unsigned()){
        const auto n=v.get<std::uint64_t>();
        require(n<=(id?2147483647ull:4294967295ull),"integer overflow");
    }else{
        const auto n=v.get<std::int64_t>();
        require(n>=(id?0:-2147483648ll) && n<=(id?2147483647ll:4294967295ll),"integer overflow");
    }
    return v.get<std::uint32_t>();
}
struct Conflict:std::invalid_argument {using std::invalid_argument::invalid_argument;};
struct Builder {
    using Row=std::pair<std::string,std::uint32_t>;
    struct Ref {std::string table,field,name;std::size_t index;};
    portable::DatabasePlan plan;
    std::map<std::string,std::string> symbolTable;
    std::vector<Ref> pending;
    std::map<std::tuple<std::string,std::uint32_t,std::string>,std::string> claims;
    std::map<Row,std::string> created;
    std::size_t count{},bytes{},legacyCount{},legacyBytes{};
    void add(const std::string& owner,const Json& data,std::size_t size){
        const bool suite=data.at("schema")==2;
        const bool bulk=data.value("bulk",false);
        require(!bulk || suite,"bulk requires schema 2");
        if(count && (bulk ? plan.bulkOwner!=owner : !plan.bulkOwner.empty()))
            throw Conflict("bulk suite requires exclusive database ownership");
        if(bulk)plan.bulkOwner=owner;
        require(size<=262144 && (bytes+=size)<=6291456 && (suite || (legacyBytes+=size)<=2097152),"database byte budget");
        require(data.is_object() && data.size()==(bulk?3u:2u) && data.at("schema").is_number_integer() &&
                (suite || data.at("schema")==1) && data.at("edits").is_array() && !data.at("edits").empty(),"expected database schema:1 or 2, edits");
        for(const auto& entry:data.at("edits")){
            require(++count<=(bulk?32768u:24576u) && (suite || ++legacyCount<=4096) && entry.is_object(),"database edit budget or invalid entry");
            portable::DatabaseEdit edit;
            edit.branchOwned=suite;
            edit.owner=owner;edit.table=entry.at("table").get<std::string>();
            if(suite && edit.table=="DropProperty"){
                const auto& ids=entry.at("layout");
                require(entry.size()==2 && ids.is_array() && !ids.empty() && ids.size()<=1024,"invalid item list");
                if(plan.layouts.contains(edit.table))throw Conflict("duplicate DropProperty list");
                for(auto& v:ids)plan.layouts[edit.table].push_back(number(v,true));
                continue;
            }
            const auto& s=schema(edit.table);
            require(bulk || s.table!="ShopProperty","ShopProperty requires bulk suite");
            const bool fixed=s.table=="CombatPrize" || s.table=="Role" || s.table=="UpgradeData" ||
                             s.table=="Introduction" || s.table=="GameString";
            require(suite || (!fixed && s.table!="Good"),edit.table+": requires schema 2");
            if(entry.contains("layout")){
                const auto& order=entry.at("layout");
                require(suite && entry.size()==2 && (s.table=="AiConfig" || s.table=="AiProperty" || s.table=="Stunt" ||
                        s.table=="Skill" || s.table=="Good" || (bulk && s.table=="Magic")) && order.is_array() && !order.empty() &&
                        order.size()<=(bulk && s.table=="Skill"?24576u:16384u),"invalid database layout");
                if(plan.layouts.contains(edit.table))throw Conflict("duplicate layout "+edit.table);
                auto& ids=plan.layouts[edit.table];
                for(auto& id:order)ids.push_back(number(id,true));
                continue;
            }
            edit.key=s.key;
            edit.id=number(entry.at("id"),true);
            require(s.table!="ShopProperty" || (edit.id && edit.id<=999),"expected shop001..shop999");
            auto path=edit.table+"."+std::to_string(edit.id);
            auto& table=plan.tables[edit.table];
            const auto& fields=entry.at("set");
            require(fields.is_object() && fields.size()<=128,path+": expected set object");
            if(entry.contains("clone")){
                require(entry.size()==5 && edit.id>0 && !fixed && edit.table!="CombatFormulaConfig",path+": invalid insertion");
                edit.clone=number(entry.at("clone"),true);
                require(s.occupied(*edit.clone) && !s.occupied(edit.id),path+": missing template or occupied id");
                const auto local=entry.at("name").get<std::string>();
                require(!local.empty() && local.size()<=64 &&
                        local.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==local.npos,path+": invalid name");
                const auto symbol=owner+":"+local;
                auto [other,ok]=created.emplace(Row{edit.table,edit.id},symbol);
                if(!ok)throw Conflict(path+" already created by "+other->second+" vs "+symbol);
                if(!plan.symbols.emplace(symbol,edit.id).second)throw Conflict("duplicate symbol "+symbol);
                symbolTable.emplace(symbol,edit.table);
            }else require(entry.size()==3 && !fields.empty() && s.occupied(edit.id),path+": missing row; insert with clone and name");
            for(auto& [field,value]:fields.items()){
                auto where=path+"."+field;
                auto [other,ok]=claims.emplace(std::make_tuple(edit.table,edit.id,field),owner);
                if(!ok)throw Conflict(where+" claimed by "+other->second+" and "+owner);
                auto& to=edit.writes[field];
                switch(s.type(field)){
                case 1:
                    if(value.is_object()){
                        require(value.size()==1 && value.at("$ref").is_string(),where+": invalid reference");
                        pending.push_back({edit.table,field,value.at("$ref").get<std::string>(),table.size()});
                    }else{
                        auto n=number(value);
                        if((!suite || edit.table=="Monster") && (field=="CA_EXPERIENCE" || field=="CA_MAX_HP" || (!suite && field=="CA_SPEED")))
                            require(n<=2147483647u && (field=="CA_EXPERIENCE" || n>0),where+": outside combat range");
                        if(edit.table=="Property" && field=="TYPE")require(n<=4,where+": invalid property type");
                        to=n;
                    }
                    break;
                case 2:{
                    if(suite && value.is_object()){
                        require(value.size()==2 && value.contains("append"),where+": invalid text delta");
                        const auto keep=number(value.at("prefixBytes"),true);
                        require(keep<=1048576,where+": excessive prefix");
                        edit.prefixBytes.emplace(field,keep);
                    }
                    auto text=(value.is_object()?value.at("append"):value).get<std::string>();
                    require(!value.is_object() || edit.prefixBytes.contains(field),where+": unsupported text delta");
                    require(text.size()<=32768 && text.find('\0')==text.npos &&
                            (field!="PA_NAME" || ((!text.empty() || edit.prefixBytes.contains(field)) && text.size()<=1024)),where+": invalid string");
                    to=std::move(text);
                    break;
                }
                case 3:{
                    require(value.is_number(),where+": expected float");
                    const auto n=value.get<double>();
                    require(std::isfinite(n) && std::abs(n)<=std::numeric_limits<float>::max(),where+": float overflow");
                    to=static_cast<float>(n);
                    break;
                }
                default:throw std::invalid_argument(where+": unknown or immutable field");
                }
            }
            table.push_back(std::move(edit));
        }
    }
    portable::DatabasePlan finish(){
        for(auto& [table,ids]:plan.layouts){
            if(table=="DropProperty"){
                for(auto id:ids)require(schema("Property").occupied(id) || created.contains(Row{"Property",id}),
                                        "unknown DropProperty item");
                continue;
            }
            const auto& s=schema(table);
            std::set<std::uint32_t> present;
            for(auto id:ids)require((s.occupied(id) || created.contains(Row{table,id})) &&
                                    present.emplace(id).second,"duplicate or unknown layout ID in "+table);
            if(!plan.tables.contains(table))throw std::invalid_argument("layout requires typed edits in "+table);
            for(auto& edit:plan.tables.at(table))
                if(!present.contains(edit.id))throw Conflict("layout dropped edited row "+table+"."+std::to_string(edit.id));
        }
        for(const auto& [table,field,symbol,index]:pending){
            require(symbolTable.contains(symbol),"unresolved database reference "+symbol);
            const auto& target=symbolTable.at(symbol);
            bool valid=(field=="AI_TYPE" && target=="AiConfig") ||
                ((field=="PA_ATTACHED_SKILL" || field=="PRA_SKILL_ID" || field=="ATTACHED_SKILL") && target=="Skill") ||
                ((field=="PRA_PRODUCT_ID" || field=="CA_LOSABLE_PROPERTY" ||
                 (field.starts_with("P_MAT_") && !field.ends_with("_NUMBER")) ||
                 (field.starts_with("MDT_") && field.ends_with("_ID"))) && (target=="Property" || target=="Equip")) ||
                (field.starts_with("MONSTER_MAGIC_") && (target=="Magic" || target=="Stunt"));
            require(valid,"incompatible database reference "+field+" -> "+symbol);
            auto& row=plan.tables.at(table).at(index);
            row.writes.at(field)=plan.symbols.at(symbol);
        }
        return std::move(plan);
    }
};
} // namespace pal4::mods::db
