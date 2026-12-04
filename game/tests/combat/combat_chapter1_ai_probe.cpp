#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include <bit>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace pal4::portable;
namespace {
std::uint32_t Word(const OriginalCombatRecord& row,std::string_view name){
    const auto* value=row.Find(name);
    if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::runtime_error("missing numeric field "+std::string(name));
    return std::get<std::uint32_t>(*value);
}
void Record(std::string_view kind,const OriginalCombatRecord& row){
    std::cout<<kind<<" ID="<<Word(row,"ID")<<'\n';
    for(const auto& [name,value]:row.fields){std::cout<<"  "<<name<<'=';std::visit([](const auto& v){std::cout<<v;},value);std::cout<<'\n';}
}
void AiRows(const OriginalDatabaseCatalogs& db,std::string_view name,std::uint32_t type){
    const auto& table=db.combat_tables.at(std::string(name));std::size_t ai=table.fields.size();
    for(std::size_t i=0;i<table.fields.size();++i)if(table.fields[i].name=="AI_TYPE")ai=i;
    if(ai==table.fields.size())throw std::runtime_error("AI_TYPE column absent");
    for(const auto& row:table.rows){if(row.size()!=table.fields.size())throw std::runtime_error("AI row width");
        if(!std::holds_alternative<std::uint32_t>(row[ai]) || std::get<std::uint32_t>(row[ai])!=type)continue;
        std::cout<<name<<'\n';for(std::size_t i=0;i<row.size();++i){std::cout<<"  "<<table.fields[i].name<<'=';std::visit([](const auto& v){std::cout<<v;},row[i]);std::cout<<'\n';}}
}
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const auto db=ReadOriginalDatabasePackage(argv[1]);const auto data=ReadOriginalCombatData(db);
        for(const auto id:{2579,2580,2602}){
            const auto& monster=data.monsters.at(id);const auto type=Word(monster,"AI_TYPE");
            std::cout<<"Monster "<<id<<" AI_TYPE="<<type<<'\n';
            for(unsigned slot=1;slot<=5;++slot){const auto key=Word(monster,"MONSTER_MAGIC_"+std::to_string(slot));
                std::cout<<"  skill_slot="<<slot<<" id="<<key<<'\n';
                if(const auto it=data.magic.find(std::bit_cast<std::int32_t>(key));it!=data.magic.end())Record("Magic",it->second);
                if(const auto it=data.stunt.find(std::bit_cast<std::int32_t>(key));it!=data.stunt.end())Record("Stunt",it->second);
            }
            AiRows(db,"AiConfig",type);AiRows(db,"AiProperty",type);
        }
        Record("Player Magic",data.magic.at(5000));
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
