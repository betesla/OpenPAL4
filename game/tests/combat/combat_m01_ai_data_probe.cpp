#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include <bit>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace pal4::portable;
namespace {
std::uint32_t Word(const OriginalCombatRecord& row,std::string_view name){const auto* value=row.Find(name);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::runtime_error("missing numeric field "+std::string(name));return std::get<std::uint32_t>(*value);}
void Print(const char* kind,const OriginalCombatRecord& row){std::cout<<kind<<" ID="<<Word(row,"ID")<<" AI_CMD_TYPE="<<Word(row,"AI_CMD_TYPE")<<" TARGET="<<Word(row,"TARGET")<<" cost="<<Word(row,kind[0]=='M'?"CONSUMED_MP":"CONSUMED_RAGE")<<" attached="<<Word(row,"ATTACHED_SKILL")<<'\n';
    for(const auto& [name,value]:row.fields){std::cout<<name<<"=";std::visit([](const auto& item){std::cout<<item;},value);std::cout<<'\n';}}
}
int main(int argc,char** argv){
    if(argc!=2)throw std::invalid_argument("game_data path required");
    const auto db=ReadOriginalDatabasePackage(argv[1]);const auto data=ReadOriginalCombatData(db);const auto& monster=data.monsters.at(2501);
    std::cout<<"Monster 2501 AI_TYPE="<<Word(monster,"AI_TYPE")<<'\n';
    for(unsigned i=1;i<=5;++i){const auto key=Word(monster,"MONSTER_MAGIC_"+std::to_string(i));std::cout<<"slot="<<i<<" id="<<key<<'\n';
        if(const auto found=data.magic.find(std::bit_cast<std::int32_t>(key));found!=data.magic.end())Print("Magic",found->second);
        if(const auto found=data.stunt.find(std::bit_cast<std::int32_t>(key));found!=data.stunt.end())Print("Stunt",found->second);
    }
}
