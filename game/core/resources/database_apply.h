#pragma once
#include "core/resources/database_rules.h"
#include "core/resources/gameplay_database.h"
#include <algorithm>
#include <limits>
#include <set>
#include <type_traits>
#include <utility>

namespace pal4::portable {
namespace database_detail {
inline std::string textDelta(const DatabaseEdit& edit,const std::string& field,const std::string& current){
    const auto& suffix=std::get<std::string>(edit.writes.at(field));
    auto prefix=edit.prefixBytes.find(field);
    if(prefix==edit.prefixBytes.end())return suffix;
    const auto n=prefix->second;
    if(n>current.size() || (n<current.size() && (static_cast<unsigned char>(current[n])&0xc0)==0x80) ||
        n+suffix.size()>1048576 || (field=="PA_NAME" && (!n || n+suffix.size()>1024)))
        throw DatabaseRecordError("invalid database UTF-8 prefix: "+field);
    return current.substr(0,n)+suffix;
}
inline OriginalTable& lookup(OriginalDatabaseCatalogs& db,const std::string& table){
    if(table=="Property")return db.property_table;
    if(table=="Prescription")return db.prescription_table;
    if(table=="Equip" || table=="Role" || table=="UpgradeData")return db.player_tables.at(table);
    if(table=="Good" || table=="ShopProperty")return db.shop_tables.at(table);
    if(table=="CombatFormulaConfig" && db.combat_formula_config)return *db.combat_formula_config;
    return db.combat_tables.at(table);
}
inline PropertyDefinition property(const std::map<std::string,std::size_t>& columns,const std::vector<RoleValue>& row){
    auto integer=[&](const char* key){return std::get<std::uint32_t>(row.at(columns.at(key)));};
    auto text=[&](const char* key)->const auto&{return std::get<std::string>(row.at(columns.at(key)));};
    PropertyDefinition value{integer("ID"),integer("TYPE"),text("PA_NAME"),text("PA_DESCRIPTION"),text("PA_PROPERTY"),
        text("PA_ICON"),text("PA_MODEL"),text("PA_TEXTURE"),text("PA_ATTACHED_EFFECT")};
    value.target_type=integer("TARGET");
    value.attached_skill=integer("PA_ATTACHED_SKILL");
    return value;
}
} // namespace database_detail

// Input is the unshared, freshly decoded catalog. Publish only by returning
// the complete value. Clones always use a pristine source, never an edited row.
inline OriginalDatabaseCatalogs ApplyDatabaseScope(OriginalDatabaseCatalogs db,const DatabasePlan& plan,bool shop){
    DatabaseProjection experience;
    std::size_t cloneBytes{};
    if(!shop && plan.layouts.contains("DropProperty")){
        auto& items=db.combat_tables.at("DropProperty");
        if(items.fields.size()!=1 || items.fields[0].name!="ITEM_ID" || items.fields[0].type!=1)
            throw DatabaseRecordError("invalid DropProperty schema");
        items.rows.clear();
        for(auto id:plan.layouts.at("DropProperty"))items.rows.push_back({id});
    }
    for(const auto& [name,edits]:plan.tables){
        if(edits.empty() || (name=="Good" || name=="ShopProperty")!=shop)continue;
        if(name=="GameString"){
            for(auto& edit:edits){
                auto& text=db.game_strings.at(edit.id);
                text=database_detail::textDelta(edit,"STRING",text);
            }
            continue;
        }
        if(name=="Introduction"){
            if(db.introductions.empty())continue; // gameplay-only reads skip the title catalog
            for(auto& edit:edits){
                auto it=std::find_if(db.introductions.begin(),db.introductions.end(),
                                     [&](const auto& row){return row.id==edit.id;});
                if(it==db.introductions.end())throw DatabaseRecordError("database Introduction: missing ID");
                for(auto& write:edit.writes){
                    auto& key=write.first;
                    auto& text=key=="NAME"?it->name:it->text;
                    text=database_detail::textDelta(edit,key,text);
                }
            }
            continue;
        }
        auto& table=database_detail::lookup(db,name);
        auto check=[&](bool ok,const std::string& message){
            if(!ok)throw DatabaseRecordError("database "+name+": "+message);
        };
        std::map<std::string,std::size_t> columns;
        for(std::size_t i=0;i<table.fields.size();++i)
            check(columns.emplace(table.fields[i].name,i).second,"duplicate field");
        const auto idColumn=columns.at(edits.front().key);
        std::map<std::uint32_t,std::size_t> rows;
        for(std::size_t i=0;i<table.rows.size();++i){
            auto& row=table.rows[i];
            check(row.size()==table.fields.size(),"invalid row width");
            std::uint32_t id=0;
            if(name=="ShopProperty"){
                const auto& key=std::get<std::string>(row.at(idColumn));
                check(key.size()==7 && key.starts_with("shop") && key.find_first_not_of("0123456789",4)==key.npos,"invalid shop key");
                for(unsigned j=4;j<7;++j)id=10*id+std::uint32_t(key[j]-'0');
                check(id!=0,"invalid shop key");
            }else id=std::get<std::uint32_t>(row.at(idColumn));
            check(rows.emplace(id,i).second,"duplicate primary key");
        }
        for(const auto& edit:edits)if(edit.clone){
            check(rows.contains(*edit.clone) && !rows.contains(edit.id),edit.owner+": missing template or duplicate id");
            check(table.rows.size()<(name=="Property"?4096u:name=="Skill"?(plan.bulkOwner.empty()?16384u:24576u):10000u),"row limit");
            const auto& source=table.rows.at(rows.at(*edit.clone));
            cloneBytes+=source.size()*sizeof(RoleValue);
            for(auto& value:source)if(auto s=std::get_if<std::string>(&value))cloneBytes+=s->size();
            check(cloneBytes<=(plan.bulkOwner.empty()?16777216u:33554432u),"cloned rows exceed memory budget");
            auto copy=source;
            if(name=="ShopProperty")copy.at(idColumn)="shop"+std::to_string(1000u+edit.id).substr(1);
            else copy.at(idColumn)=edit.id;
            rows.emplace(edit.id,table.rows.size());
            table.rows.push_back(std::move(copy));
        }
        for(const auto& edit:edits){
            check(rows.contains(edit.id),edit.owner+": missing id "+std::to_string(edit.id));
            auto& row=table.rows.at(rows.at(edit.id));
            if(edit.branchOwned && !edit.clone && name=="Property" && edit.writes.contains("TYPE")){
                const auto from=std::get<std::uint32_t>(row.at(columns.at("TYPE")));
                const auto to=std::get<std::uint32_t>(edit.writes.at("TYPE"));
                check(from<5 && to<5,"invalid private item category");
                if(from!=to)experience.categories.emplace(edit.id,std::make_pair(from,to));
            }
            const bool award=!edit.branchOwned && name=="Monster" && (edit.clone || edit.writes.contains("CA_EXPERIENCE"));
            if(award)experience.original[edit.id]=edit.clone?0u:std::get<std::uint32_t>(row.at(columns.at("CA_EXPERIENCE")));
            for(const auto& [field,value]:edit.writes){
                check(columns.contains(field) && field!=edit.key,edit.owner+": missing or immutable "+field);
                const auto col=columns.at(field);
                check(row.at(col).index()==value.index() && table.fields[col].type==value.index()+1,edit.owner+": type changed "+field);
                if(edit.prefixBytes.contains(field))
                    row[col]=database_detail::textDelta(edit,field,std::get<std::string>(row[col]));
                else row[col]=value;
            }
            if(award){
                const auto now=std::get<std::uint32_t>(row.at(columns.at("CA_EXPERIENCE")));
                experience.deltas[edit.owner][edit.id]=std::int64_t(now)-experience.original.at(edit.id);
            }
            if(name=="Property")db.properties.insert_or_assign(edit.id,database_detail::property(columns,row));
        }
        if(auto layout=plan.layouts.find(name);layout!=plan.layouts.end()){
            decltype(table.rows) ordered;
            ordered.reserve(layout->second.size());
            for(auto id:layout->second)ordered.push_back(std::move(table.rows.at(rows.at(id))));
            table.rows=std::move(ordered);
        }
    }
    // Check resolved IDs after every clone and layout, before publishing this scope.
    if(!plan.bulkOwner.empty()){
        auto validate=[&](const OriginalTable& table,auto& ids,const char* target){
            for(std::size_t col=0;col<table.fields.size();++col){
                if(table.fields[col].name!=target)continue;
                for(const auto& row:table.rows){
                    auto& value=std::get<typename std::decay_t<decltype(ids)>::key_type>(row.at(col));
                    if(!ids.contains(value))throw DatabaseRecordError("bulk: dangling reference "+std::string(target));
                }
            }
        };
        if(shop){
            std::set<std::string> shops{""};
            for(auto& row:db.shop_tables.at("ShopProperty").rows)shops.emplace(std::get<std::string>(row.at(0)));
            validate(db.shop_tables.at("Good"),shops,"SHOP_ID");
        }else{
            using Ids=std::set<std::uint32_t>;
            auto collect=[&](std::initializer_list<const char*> names){
                Ids values{0,0xffffffffu};
                for(auto name:names)for(auto& row:database_detail::lookup(db,name).rows)
                    values.emplace(std::get<std::uint32_t>(row.at(0)));
                return values;
            };
            auto skills=collect({"Skill"}),magic=collect({"Magic"}),actions=collect({"Magic","Stunt"});
            auto ai=collect({"AiConfig"}),items=collect({"Property","Equip"});
            for(auto name:{"Skill","Magic","Stunt","Monster","Equip","AiProperty","Property","Prescription","Role","UpgradeData","CombatPrize"}){
                const auto& table=database_detail::lookup(db,name);
                for(auto field:{"ATTACHED_SKILL","PA_ATTACHED_SKILL","EA_SKILL_ID","PRA_SKILL_ID"})validate(table,skills,field);
                validate(table,magic,"PARENT_MAGIC");
                validate(table,ai,"AI_TYPE");
                validate(table,items,"CA_LOSABLE_PROPERTY");
                validate(table,items,"PRA_PRODUCT_ID");
                for(auto& f:table.fields){
                    if(f.name.starts_with("MONSTER_MAGIC_"))validate(table,actions,f.name.c_str());
                    if(f.name.starts_with("MDT_") && f.name.ends_with("_ID"))validate(table,items,f.name.c_str());
                }
            }
        }
    }
    if(!shop)databaseProjection=std::move(experience);
    return db;
}
inline OriginalDatabaseCatalogs ApplyDatabaseRules(OriginalDatabaseCatalogs db,const DatabasePlan& plan){
    return ApplyDatabaseScope(std::move(db),plan,false);
}
} // namespace pal4::portable
