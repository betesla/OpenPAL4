#include "core/combat/combat_ai_catalog.h"
#include "core/resources/original_database.h"
#include "core/session/game_data_resource_names.h"
#include <array>
#include <bit>
#include <stdexcept>
#include <string>
using namespace pal4::portable;
namespace {
OriginalTable Table(bool config){
    OriginalTable result;const auto count=config?14u:17u;
    for(unsigned i=0;i<count;++i){
        std::string name;
        if(config)name=i?std::string(pal4::GameDataResourceNames::NameAt(0x8ee710u+16u*(i-1u)).value()):"AI_TYPE";
        else if(i<4u)name=std::array{"ID","AI_TYPE","TEAM_STATE","ENEMY_STATE"}[i];
        else name=std::string(pal4::GameDataResourceNames::NameAt(0x8ee640u+16u*(i-4u)).value());
        result.fields.push_back({name,(config?i==0u:i<4u)?1u:3u,{}});
    }
    return result;
}
std::vector<RoleValue> Row(bool config,std::uint32_t id,float value){
    std::vector<RoleValue> row;const auto count=config?14u:17u;
    for(unsigned i=0;i<count;++i)if(config?i==0u:i<4u)row.emplace_back(i?0u:id);else row.emplace_back(value);
    return row;
}
}
int main(){
    OriginalDatabaseCatalogs db;auto config=Table(true),property=Table(false);
    config.rows={Row(true,7u,0.1f),Row(true,9u,0.2f),Row(true,7u,0.3f)};
    property.rows={Row(false,12u,0.0f),Row(false,13u,0.0f)};
    db.combat_tables.emplace("AiConfig",config);db.combat_tables.emplace("AiProperty",property);
    CombatAiCatalog catalog(db);
    if(catalog.Configs().size()!=2u || catalog.Configs()[0][0]!=7u || catalog.Configs()[1][0]!=9u ||
       catalog.Configs()[0][1]!=std::bit_cast<std::uint32_t>(0.3f) || catalog.Properties().size()!=2u)
        throw std::runtime_error("AI catalog order or replacement");
    db.combat_tables.at("AiProperty").rows[0][8]=1.0f;
    db.combat_tables.at("AiProperty").rows[0][9]=1.0f;
    bool rejected=false;try{CombatAiCatalog invalid(db);}catch(const std::runtime_error&){rejected=true;}
    if(!rejected)throw std::runtime_error("AI invalid property weights accepted");
}
